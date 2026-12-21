/*
 * Clanker: the calculator's Everyday mode (percent of, percent change, discount, tip and tax).
 * Opened from the Mode list or the keypad's right-click menu (motif.c).
 * Messages: set 7 of dtcalc.msg.
 *
 * One window, built on first use and reused after.  A Calculation
 * option menu picks a page; each page has labelled input fields and
 * result labels that update as the user types.  Input that is empty
 * or not a number leaves the results blank; a division by zero shows
 * a dash.
 *
 * Kept to C89 and Motif 1.2/2.1 widgets (XmForm, XmTextField, XmLabel,
 * option menu, radio box, push buttons) so it builds on old systems.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <Xm/Xm.h>
#include <Xm/Form.h>
#include <Xm/Label.h>
#include <Xm/TextF.h>
#include <Xm/PushB.h>
#include <Xm/ToggleB.h>
#include <Xm/RowColumn.h>
#include <Xm/Separator.h>
#include "calctool.h"
#include "extramodes.h"

#define EV_MAXIN   3
#define EV_MAXOUT  3
#define EV_BUFSIZE 64          /* every formatted result fits in this */
#define EV_FIELDMAX 32         /* longest text a field accepts */

#define EV_PERCENT_OF 0
#define EV_CHANGE     1
#define EV_DISCOUNT   2
#define EV_TIP        3
#define EV_TAX        4
#define EV_NCALC      5

/* How a result is shown. */
#define EV_NUMBER  0           /* up to 4 decimals, trailing zeros dropped */
#define EV_MONEY   1           /* always 2 decimals */
#define EV_PCT     2           /* up to 2 decimals and a % sign */
#define EV_SPCT    3           /* like EV_PCT, with a + or - sign */

/* Message numbers (set 7). */
#define EV_M_TITLE        1
#define EV_M_CALCULATION  2
#define EV_M_TOTAL       22
#define EV_M_ADDTAX      26
#define EV_M_REMOVETAX   27
#define EV_M_NET         29
#define EV_M_CLOSE       30

typedef struct
{
  int         name_msg;
  const char *name;
  int         nin;
  int         in_msg[EV_MAXIN];
  const char *in_def[EV_MAXIN];
  int         in_pct[EV_MAXIN];         /* field may end in "%" */
  int         nout;
  int         out_msg[EV_MAXOUT];
  const char *out_def[EV_MAXOUT];
} EvCalcDef;

static const EvCalcDef ev_defs[EV_NCALC] =
{
  { 3, "Percent of",
    2, { 8, 9, 0 }, { "Percent (%):", "Of:", NULL }, { 1, 0, 0 },
    1, { 10, 0, 0 }, { "Result:", NULL, NULL } },
  { 4, "Percent change",
    2, { 11, 12, 0 }, { "From:", "To:", NULL }, { 0, 0, 0 },
    1, { 13, 0, 0 }, { "Change:", NULL, NULL } },
  { 5, "Discount",
    2, { 14, 15, 0 }, { "Price:", "Discount (%):", NULL }, { 0, 1, 0 },
    2, { 16, 17, 0 }, { "Sale price:", "You save:", NULL } },
  { 6, "Tip",
    3, { 18, 19, 20 }, { "Bill:", "Tip (%):", "People:" }, { 0, 1, 0 },
    3, { 21, 22, 23 }, { "Tip:", "Total:", "Per person:" } },
  { 7, "Tax",
    2, { 24, 25, 0 }, { "Amount:", "Tax rate (%):", NULL }, { 0, 1, 0 },
    2, { 28, EV_M_TOTAL, 0 }, { "Tax:", "Total:", NULL } }
};

typedef struct
{
  int    calc;
  Widget page;
  Widget in[EV_MAXIN];
  Widget outname[EV_MAXOUT];
  Widget out[EV_MAXOUT];
  Widget tax_add;
  Widget tax_remove;
  int    tax_removing;           /* last mode the output labels show */
} EvPage;

static Widget everyday_dialog = NULL;
static EvPage ev_pages[EV_NCALC];
static int    ev_current = EV_PERCENT_OF;

static void
ev_set_label(Widget w, const char *text)
{
  XmString xs;

  xs = XmStringCreateLocalized((char *) text);
  XtVaSetValues(w, XmNlabelString, xs, NULL);
  XmStringFree(xs);
}

/*
 * Reads a field as a number.  The whole field must be used: blanks
 * around it are fine, and a field marked allow_pct may end in "%".
 * Returns 1 and stores the value only for a finite number.
 */
static int
ev_parse(Widget w, int allow_pct, double *out)
{
  char  *s, *p, *end;
  double num;
  int    ok = 0;

  s = XmTextFieldGetString(w);
  if (s == NULL)
    return 0;
  p = s;
  while (isspace((unsigned char) *p))
    p++;
  if (*p != '\0')
    {
      num = strtod(p, &end);
      if (end != p)
        {
          while (isspace((unsigned char) *end))
            end++;
          if (allow_pct && *end == '%')
            {
              end++;
              while (isspace((unsigned char) *end))
                end++;
            }
          /* num == num rejects NaN, num - num == 0 rejects infinities. */
          if (*end == '\0' && num == num && num - num == 0.0)
            {
              *out = num;
              ok = 1;
            }
        }
    }
  XtFree(s);
  return ok;
}

/* Drops trailing zeros after the decimal separator (. or , by locale). */
static void
ev_trim(char *buf)
{
  char *sep, *end;

  sep = strchr(buf, '.');
  if (sep == NULL)
    sep = strchr(buf, ',');
  if (sep == NULL)
    return;
  end = buf + strlen(buf);
  while (end > sep + 1 && end[-1] == '0')
    end--;
  if (end == sep + 1)
    end = sep;
  *end = '\0';
}

/* Formats num into buf (EV_BUFSIZE bytes) the way kind asks for. */
static void
ev_format(char *buf, double num, int kind)
{
  int    decimals;
  double half;

  if (!(num == num && num - num == 0.0))
    {
      strcpy(buf, "-");
      return;
    }
  decimals = (kind == EV_MONEY || kind == EV_PCT || kind == EV_SPCT) ? 2 : 4;

  if (fabs(num) >= 1e15)
    {
      /* %f of a huge number would be hundreds of digits long. */
      sprintf(buf, "%.6g", num);
    }
  else
    {
      half = (decimals == 2) ? 0.005 : 0.00005;
      if (fabs(num) < half)
        num = 0.0;                /* no "-0.00" */
      if (kind == EV_SPCT && num > 0.0)
        sprintf(buf, "+%.*f", decimals, num);
      else
        sprintf(buf, "%.*f", decimals, num);
      if (kind != EV_MONEY)
        ev_trim(buf);
    }
  if (kind == EV_PCT || kind == EV_SPCT)
    strcat(buf, "%");
}

static void
ev_show(EvPage *pg, int i, int have, double num, int kind)
{
  char buf[EV_BUFSIZE];

  if (have)
    ev_format(buf, num, kind);
  else
    strcpy(buf, " ");           /* a blank, so the row keeps its height */
  ev_set_label(pg->out[i], buf);
}

/* Shows a dash: the inputs are valid but the result divides by zero. */
static void
ev_dash(EvPage *pg, int i)
{
  ev_set_label(pg->out[i], "-");
}

static void
ev_update(EvPage *pg)
{
  const EvCalcDef *d = &ev_defs[pg->calc];
  double in[EV_MAXIN];
  int    ok[EV_MAXIN];
  int    i, removing;

  for (i = 0; i < EV_MAXIN; i++)
    {
      in[i] = 0.0;
      ok[i] = (i < d->nin) ? ev_parse(pg->in[i], d->in_pct[i], &in[i]) : 0;
    }

  switch (pg->calc)
    {
    case EV_PERCENT_OF:
      ev_show(pg, 0, ok[0] && ok[1], in[0] * in[1] / 100.0, EV_NUMBER);
      break;

    case EV_CHANGE:
      if (ok[0] && ok[1] && in[0] == 0.0)
        ev_dash(pg, 0);
      else
        ev_show(pg, 0, ok[0] && ok[1],
                (in[1] - in[0]) / fabs(in[0]) * 100.0, EV_SPCT);
      break;

    case EV_DISCOUNT:
      ev_show(pg, 0, ok[0] && ok[1], in[0] - in[0] * in[1] / 100.0, EV_MONEY);
      ev_show(pg, 1, ok[0] && ok[1], in[0] * in[1] / 100.0, EV_MONEY);
      break;

    case EV_TIP:
      ev_show(pg, 0, ok[0] && ok[1], in[0] * in[1] / 100.0, EV_MONEY);
      ev_show(pg, 1, ok[0] && ok[1], in[0] + in[0] * in[1] / 100.0, EV_MONEY);
      if (ok[0] && ok[1] && ok[2] && in[2] <= 0.0)
        ev_dash(pg, 2);
      else
        ev_show(pg, 2, ok[0] && ok[1] && ok[2],
                (in[0] + in[0] * in[1] / 100.0) / in[2], EV_MONEY);
      break;

    case EV_TAX:
      removing = XmToggleButtonGetState(pg->tax_remove) ? 1 : 0;
      if (removing != pg->tax_removing)
        {
          pg->tax_removing = removing;
          if (removing)
            ev_set_label(pg->outname[1],
                         GETMESSAGE(7, EV_M_NET, "Net amount:"));
          else
            ev_set_label(pg->outname[1],
                         GETMESSAGE(7, EV_M_TOTAL, "Total:"));
        }
      if (!removing)
        {
          ev_show(pg, 0, ok[0] && ok[1], in[0] * in[1] / 100.0, EV_MONEY);
          ev_show(pg, 1, ok[0] && ok[1], in[0] + in[0] * in[1] / 100.0,
                  EV_MONEY);
        }
      else if (ok[0] && ok[1] && 1.0 + in[1] / 100.0 == 0.0)
        {
          ev_dash(pg, 0);
          ev_dash(pg, 1);
        }
      else
        {
          double net = 0.0;

          if (ok[0] && ok[1])
            net = in[0] / (1.0 + in[1] / 100.0);
          ev_show(pg, 0, ok[0] && ok[1], in[0] - net, EV_MONEY);
          ev_show(pg, 1, ok[0] && ok[1], net, EV_MONEY);
        }
      break;
    }
}

/*ARGSUSED*/
static void
ev_changed_cb(Widget w, XtPointer client, XtPointer call)
{
  ev_update((EvPage *) client);
}

/*ARGSUSED*/
static void
ev_pick_cb(Widget w, XtPointer client, XtPointer call)
{
  EvPage *pg = (EvPage *) client;

  if (pg->calc == ev_current)
    return;
  XtUnmanageChild(ev_pages[ev_current].page);
  ev_current = pg->calc;
  XtManageChild(pg->page);
  XmProcessTraversal(pg->in[0], XmTRAVERSE_CURRENT);
}

/*ARGSUSED*/
static void
ev_close_cb(Widget w, XtPointer client, XtPointer call)
{
  if (everyday_dialog != NULL)
    XtUnmanageChild(everyday_dialog);
}

/* Puts a name label to the left of w, lined up with it. */
static Widget
ev_row_name(Widget page, Widget w, const char *text)
{
  Widget   l;
  XmString xs;
  Arg      args[10];
  int      n = 0;

  xs = XmStringCreateLocalized((char *) text);
  XtSetArg(args[n], XmNlabelString, xs); n++;
  XtSetArg(args[n], XmNalignment, XmALIGNMENT_END); n++;
  XtSetArg(args[n], XmNleftAttachment, XmATTACH_FORM); n++;
  XtSetArg(args[n], XmNrightAttachment, XmATTACH_WIDGET); n++;
  XtSetArg(args[n], XmNrightWidget, w); n++;
  XtSetArg(args[n], XmNrightOffset, 6); n++;
  XtSetArg(args[n], XmNtopAttachment, XmATTACH_OPPOSITE_WIDGET); n++;
  XtSetArg(args[n], XmNtopWidget, w); n++;
  XtSetArg(args[n], XmNbottomAttachment, XmATTACH_OPPOSITE_WIDGET); n++;
  XtSetArg(args[n], XmNbottomWidget, w); n++;
  l = XmCreateLabel(page, "name", args, n);
  XmStringFree(xs);
  XtManageChild(l);
  return l;
}

/* Attachments for the right-hand column, below prev (or the top). */
static int
ev_right_column(Arg *args, int n, Widget prev)
{
  XtSetArg(args[n], XmNleftAttachment, XmATTACH_POSITION); n++;
  XtSetArg(args[n], XmNleftPosition, 50); n++;
  XtSetArg(args[n], XmNrightAttachment, XmATTACH_FORM); n++;
  if (prev == NULL)
    {
      XtSetArg(args[n], XmNtopAttachment, XmATTACH_FORM); n++;
    }
  else
    {
      XtSetArg(args[n], XmNtopAttachment, XmATTACH_WIDGET); n++;
      XtSetArg(args[n], XmNtopWidget, prev); n++;
    }
  XtSetArg(args[n], XmNtopOffset, 4); n++;
  return n;
}

static void
ev_build_page(Widget form, Widget above, Widget below, int calc)
{
  const EvCalcDef *d = &ev_defs[calc];
  EvPage *pg = &ev_pages[calc];
  Widget  prev = NULL;
  Arg     args[16];
  int     i, n;

  pg->calc = calc;
  pg->tax_removing = 0;

  n = 0;
  XtSetArg(args[n], XmNleftAttachment, XmATTACH_FORM); n++;
  XtSetArg(args[n], XmNleftOffset, 8); n++;
  XtSetArg(args[n], XmNrightAttachment, XmATTACH_FORM); n++;
  XtSetArg(args[n], XmNrightOffset, 8); n++;
  XtSetArg(args[n], XmNtopAttachment, XmATTACH_WIDGET); n++;
  XtSetArg(args[n], XmNtopWidget, above); n++;
  XtSetArg(args[n], XmNtopOffset, 6); n++;
  XtSetArg(args[n], XmNbottomAttachment, XmATTACH_WIDGET); n++;
  XtSetArg(args[n], XmNbottomWidget, below); n++;
  XtSetArg(args[n], XmNbottomOffset, 6); n++;
  XtSetArg(args[n], XmNfractionBase, 100); n++;
  pg->page = XmCreateForm(form, "page", args, n);

  for (i = 0; i < d->nin; i++)
    {
      n = ev_right_column(args, 0, prev);
      XtSetArg(args[n], XmNcolumns, 14); n++;
      XtSetArg(args[n], XmNmaxLength, EV_FIELDMAX); n++;
      pg->in[i] = XmCreateTextField(pg->page, "input", args, n);
      XtAddCallback(pg->in[i], XmNvalueChangedCallback, ev_changed_cb,
                    (XtPointer) pg);
      XtManageChild(pg->in[i]);
      ev_row_name(pg->page, pg->in[i],
                  GETMESSAGE(7, d->in_msg[i], (char *) d->in_def[i]));
      prev = pg->in[i];
    }

  if (calc == EV_TAX)
    {
      Widget   radio;
      XmString xs;

      n = ev_right_column(args, 0, prev);
      XtSetArg(args[n], XmNorientation, XmVERTICAL); n++;
      radio = XmCreateRadioBox(pg->page, "taxMode", args, n);

      xs = XmStringCreateLocalized(GETMESSAGE(7, EV_M_ADDTAX, "Add tax"));
      n = 0;
      XtSetArg(args[n], XmNlabelString, xs); n++;
      XtSetArg(args[n], XmNset, True); n++;
      pg->tax_add = XmCreateToggleButton(radio, "addTax", args, n);
      XmStringFree(xs);

      xs = XmStringCreateLocalized(GETMESSAGE(7, EV_M_REMOVETAX,
                                              "Remove included tax"));
      n = 0;
      XtSetArg(args[n], XmNlabelString, xs); n++;
      XtSetArg(args[n], XmNset, False); n++;
      pg->tax_remove = XmCreateToggleButton(radio, "removeTax", args, n);
      XmStringFree(xs);

      XtAddCallback(pg->tax_add, XmNvalueChangedCallback, ev_changed_cb,
                    (XtPointer) pg);
      XtAddCallback(pg->tax_remove, XmNvalueChangedCallback, ev_changed_cb,
                    (XtPointer) pg);
      XtManageChild(pg->tax_add);
      XtManageChild(pg->tax_remove);
      XtManageChild(radio);
      prev = radio;
    }

  for (i = 0; i < d->nout; i++)
    {
      XmString xs = XmStringCreateLocalized(" ");

      n = ev_right_column(args, 0, prev);
      if (i == 0)
        {
          /* A little extra room between the inputs and the results:
           * ev_right_column's last argument is the top offset. */
          XtSetArg(args[n - 1], XmNtopOffset, 12);
        }
      XtSetArg(args[n], XmNlabelString, xs); n++;
      XtSetArg(args[n], XmNalignment, XmALIGNMENT_BEGINNING); n++;
      XtSetArg(args[n], XmNrecomputeSize, False); n++;
      pg->out[i] = XmCreateLabel(pg->page, "result", args, n);
      XmStringFree(xs);
      XtManageChild(pg->out[i]);
      pg->outname[i] = ev_row_name(pg->page, pg->out[i],
                         GETMESSAGE(7, d->out_msg[i], (char *) d->out_def[i]));
      prev = pg->out[i];
    }
}

static void
ev_build(Widget parent)
{
  Widget   form, pulldown, menu, sep, close;
  Widget   items[EV_NCALC];
  XmString xs;
  Arg      args[16];
  int      i, n;

  xs = XmStringCreateLocalized(GETMESSAGE(7, EV_M_TITLE, "Everyday"));
  n = 0;
  XtSetArg(args[n], XmNdialogTitle, xs); n++;
  XtSetArg(args[n], XmNautoUnmanage, False); n++;
  XtSetArg(args[n], XmNnoResize, False); n++;
  form = XmCreateFormDialog(parent, "everydayMode", args, n);
  XmStringFree(xs);
  everyday_dialog = form;

  pulldown = XmCreatePulldownMenu(form, "calcPulldown", NULL, 0);
  for (i = 0; i < EV_NCALC; i++)
    {
      xs = XmStringCreateLocalized(GETMESSAGE(7, ev_defs[i].name_msg,
                                              (char *) ev_defs[i].name));
      n = 0;
      XtSetArg(args[n], XmNlabelString, xs); n++;
      items[i] = XmCreatePushButton(pulldown, "calc", args, n);
      XmStringFree(xs);
      XtAddCallback(items[i], XmNactivateCallback, ev_pick_cb,
                    (XtPointer) &ev_pages[i]);
      XtManageChild(items[i]);
    }

  xs = XmStringCreateLocalized(GETMESSAGE(7, EV_M_CALCULATION,
                                          "Calculation:"));
  n = 0;
  XtSetArg(args[n], XmNlabelString, xs); n++;
  XtSetArg(args[n], XmNsubMenuId, pulldown); n++;
  XtSetArg(args[n], XmNmenuHistory, items[ev_current]); n++;
  XtSetArg(args[n], XmNtopAttachment, XmATTACH_FORM); n++;
  XtSetArg(args[n], XmNtopOffset, 8); n++;
  XtSetArg(args[n], XmNleftAttachment, XmATTACH_FORM); n++;
  XtSetArg(args[n], XmNleftOffset, 8); n++;
  menu = XmCreateOptionMenu(form, "calcMenu", args, n);
  XmStringFree(xs);
  XtManageChild(menu);

  xs = XmStringCreateLocalized(GETMESSAGE(7, EV_M_CLOSE, "Close"));
  n = 0;
  XtSetArg(args[n], XmNlabelString, xs); n++;
  XtSetArg(args[n], XmNbottomAttachment, XmATTACH_FORM); n++;
  XtSetArg(args[n], XmNbottomOffset, 8); n++;
  XtSetArg(args[n], XmNrightAttachment, XmATTACH_FORM); n++;
  XtSetArg(args[n], XmNrightOffset, 8); n++;
  close = XmCreatePushButton(form, "close", args, n);
  XmStringFree(xs);
  XtAddCallback(close, XmNactivateCallback, ev_close_cb, NULL);
  XtManageChild(close);

  n = 0;
  XtSetArg(args[n], XmNleftAttachment, XmATTACH_FORM); n++;
  XtSetArg(args[n], XmNrightAttachment, XmATTACH_FORM); n++;
  XtSetArg(args[n], XmNbottomAttachment, XmATTACH_WIDGET); n++;
  XtSetArg(args[n], XmNbottomWidget, close); n++;
  XtSetArg(args[n], XmNbottomOffset, 8); n++;
  sep = XmCreateSeparator(form, "sep", args, n);
  XtManageChild(sep);

  /* Escape closes the window, like any dialog's Cancel. */
  XtVaSetValues(form, XmNcancelButton, close, NULL);

  for (i = 0; i < EV_NCALC; i++)
    ev_build_page(form, menu, sep, i);
  XtManageChild(ev_pages[ev_current].page);
}

void
everyday_show(Widget parent)
{
  if (everyday_dialog == NULL)
    ev_build(parent);
  XtManageChild(everyday_dialog);
  XmProcessTraversal(ev_pages[ev_current].in[0], XmTRAVERSE_CURRENT);
}
