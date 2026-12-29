/*
 * Clanker: the calculator's History window (results of the session).
 * Opened from the Options menu or the keypad's right-click menu
 * (motif.c).  Messages: set 8 of dtcalc.msg.
 *
 * Every "=" that completes an operation (do_calc in functions.c) adds
 * an entry such as "12 + 30 = 42"; the newest is at the top and the
 * last HIST_MAX are kept, in memory only, for this session.  In the
 * window the user can Copy an entry's result to the clipboard, or Use
 * it, which puts the value back in the calculator's display (as the
 * exact number, so a later change of base or notation does not alter
 * it).  Double-clicking an entry also uses it.
 *
 * Kept to C89 and Motif 1.2/2.1 calls (XmForm, a scrolled XmList,
 * push buttons, XmClipboard) so it builds on old systems.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <Xm/Xm.h>
#include <Xm/Form.h>
#include <Xm/List.h>
#include <Xm/PushB.h>
#include <Xm/CutPaste.h>
#include "calctool.h"
#include "extramodes.h"

#define HIST_MAX   50
#define HIST_NUM   (MAX_DIGITS + 32)      /* one formatted number */
#define HIST_TEXT  (3 * HIST_NUM + 16)    /* "a op b = r" */

typedef struct {
  char text[HIST_TEXT];          /* shown in the list */
  char result[HIST_NUM];         /* copied to the clipboard */
  int  mp[MP_SIZE];              /* put back in the display */
} HistEntry;

static HistEntry *hist = NULL;   /* hist[0] is the newest */
static int        nhist = 0;

static Widget hist_dialog = NULL;
static Widget hist_list, copy_btn, use_btn;

/* Operands of the "=" being computed, set by history_begin(). */
static int  pending = 0;
static char pend_left[HIST_NUM], pend_right[HIST_NUM];
static const char *pend_op;

static char *
Msg(int n, const char *s)
{
  return GETMESSAGE(8, n, (char *) s);
}

/* Copy a formatted number, without the padding make_number() may add. */
static void
CopyNumber(char *dst, const char *src)
{
  size_t len;

  while (*src == ' ')
    src++;
  strncpy(dst, src, HIST_NUM - 1);
  dst[HIST_NUM - 1] = '\0';
  len = strlen(dst);
  while (len > 0 && dst[len - 1] == ' ')
    dst[--len] = '\0';
}

static const char *
OpName(int op)
{
  if (IS_KEY(op, KEY_ADD))  return "+";
  if (IS_KEY(op, KEY_SUB))  return "-";
  if (op == '*' || IS_KEY(op, KEY_MUL)) return "x";
  if (IS_KEY(op, KEY_DIV))  return "/";
  if (IS_KEY(op, KEY_PER))  return "%";
  if (IS_KEY(op, KEY_YTOX)) return "^";
  if (IS_KEY(op, KEY_AND))  return "AND";
  if (IS_KEY(op, KEY_OR))   return "OR";
  if (IS_KEY(op, KEY_XOR))  return "XOR";
  if (IS_KEY(op, KEY_XNOR)) return "XNOR";
  return NULL;
}

static int
Selected(void)
{
  int *pos = NULL, npos = 0, k = -1;

  if (hist_list != NULL && XmListGetSelectedPos(hist_list, &pos, &npos))
    {
      if (npos > 0 && pos[0] >= 1 && pos[0] <= nhist)
        k = pos[0] - 1;
      XtFree((char *) pos);
    }
  return k;
}

static void
Sensitize(void)
{
  Boolean on = (Selected() >= 0);

  XtSetSensitive(copy_btn, on);
  XtSetSensitive(use_btn, on);
}

/* Called by do_calc() before it computes; notes "left op right" if
 * this is an "=" that completes an operation. */
void
history_begin(void)
{
  const char *op;
  int saved_error;

  pending = 0;
  if (!IS_KEY(v->current, KEY_EQ) || v->error)
    return;
  op = OpName(v->cur_op);
  if (op == NULL)
    return;
  /* make_number() can flag an error for numbers it cannot show; the
   * operands were already shown, but do not let this change anything. */
  saved_error = v->error;
  CopyNumber(pend_left, make_number(v->MPresult, TRUE));
  CopyNumber(pend_right, make_number(v->MPdisp_val, TRUE));
  v->error = saved_error;
  pend_op = op;
  pending = 1;
}

/* Called by do_calc() after the result is shown. */
void
history_end(void)
{
  HistEntry *e;
  XmString xs;
  int count = 0;

  if (!pending)
    return;
  pending = 0;
  if (v->error)
    return;
  if (hist == NULL)
    {
      hist = (HistEntry *) calloc(HIST_MAX, sizeof(HistEntry));
      if (hist == NULL)
        return;
    }
  if (nhist == HIST_MAX)
    nhist--;
  memmove(&hist[1], &hist[0], nhist * sizeof(HistEntry));
  nhist++;
  e = &hist[0];
  CopyNumber(e->result, v->display);
  sprintf(e->text, "%s %s %s = %s", pend_left, pend_op, pend_right,
          e->result);
  mpstr(v->MPresult, e->mp);

  if (hist_list != NULL)
    {
      xs = XmStringCreateLocalized(e->text);
      XmListAddItemUnselected(hist_list, xs, 1);
      XmStringFree(xs);
      XtVaGetValues(hist_list, XmNitemCount, &count, NULL);
      if (count > nhist)            /* the oldest fell off the end */
        XmListDeleteItemsPos(hist_list, count - nhist, nhist + 1);
      Sensitize();
    }
}

static void
CopyCB(Widget w, XtPointer client, XtPointer call)
{
  int k = Selected();
  long item_id = 0;
  XmString label;
  Display *dpy;
  Window win;
  Time t;

  if (k < 0)
    return;
  dpy = XtDisplay(hist_dialog);
  win = XtWindow(hist_dialog);
  t = XtLastTimestampProcessed(dpy);
  label = XmStringCreateLocalized("dtcalc");
  if (XmClipboardStartCopy(dpy, win, label, t, hist_dialog, NULL,
                           &item_id) == ClipboardSuccess)
    {
      XmClipboardCopy(dpy, win, item_id, "STRING", hist[k].result,
                      (unsigned long) strlen(hist[k].result), 0, NULL);
      XmClipboardEndCopy(dpy, win, item_id);
    }
  XmStringFree(label);
}

static void
UseEntry(int k)
{
  if (k < 0 || k >= nhist || v->error)
    return;
  mpstr(hist[k].mp, v->MPdisp_val);
  show_display(v->MPdisp_val);
}

static void
UseCB(Widget w, XtPointer client, XtPointer call)
{
  UseEntry(Selected());
}

static void
DefaultCB(Widget w, XtPointer client, XtPointer call)
{
  XmListCallbackStruct *cb = (XmListCallbackStruct *) call;

  if (cb != NULL)
    UseEntry(cb->item_position - 1);
}

static void
SelectCB(Widget w, XtPointer client, XtPointer call)
{
  Sensitize();
}

static void
ClearCB(Widget w, XtPointer client, XtPointer call)
{
  nhist = 0;
  XmListDeleteAllItems(hist_list);
  Sensitize();
}

static void
CloseCB(Widget w, XtPointer client, XtPointer call)
{
  XtUnmanageChild(hist_dialog);
}

static Widget
Button(Widget form, const char *name, int msg, const char *label,
       int left, XtCallbackProc cb)
{
  Widget b;
  XmString xs;

  xs = XmStringCreateLocalized(Msg(msg, label));
  b = XtVaCreateManagedWidget(name, xmPushButtonWidgetClass, form,
                              XmNlabelString, xs,
                              XmNleftAttachment, XmATTACH_POSITION,
                              XmNleftPosition, left,
                              XmNrightAttachment, XmATTACH_POSITION,
                              XmNrightPosition, left + 21,
                              XmNbottomAttachment, XmATTACH_FORM,
                              XmNbottomOffset, 8,
                              NULL);
  XmStringFree(xs);
  XtAddCallback(b, XmNactivateCallback, cb, NULL);
  return b;
}

static void
Build(Widget parent)
{
  Widget form, clear, close;
  Arg args[8];
  XmString xs;
  int i;

  xs = XmStringCreateLocalized(Msg(1, "History"));
  XtSetArg(args[0], XmNdialogTitle, xs);
  XtSetArg(args[1], XmNautoUnmanage, False);
  XtSetArg(args[2], XmNfractionBase, 100);
  form = XmCreateFormDialog(parent, "historyWindow", args, 3);
  XmStringFree(xs);
  hist_dialog = form;

  copy_btn = Button(form, "copy",  2, "Copy",  2,   CopyCB);
  use_btn  = Button(form, "use",   3, "Use",   27, UseCB);
  clear    = Button(form, "clear", 4, "Clear", 52, ClearCB);
  close    = Button(form, "close", 5, "Close", 77, CloseCB);

  i = 0;
  XtSetArg(args[i], XmNvisibleItemCount, 10);                 i++;
  XtSetArg(args[i], XmNselectionPolicy, XmBROWSE_SELECT);     i++;
  XtSetArg(args[i], XmNscrollBarDisplayPolicy, XmSTATIC);     i++;
  XtSetArg(args[i], XmNlistSizePolicy, XmCONSTANT);           i++;
  XtSetArg(args[i], XmNwidth, 320);                           i++;
  hist_list = XmCreateScrolledList(form, "list", args, i);
  XtVaSetValues(XtParent(hist_list),
                XmNleftAttachment, XmATTACH_FORM,
                XmNleftOffset, 8,
                XmNrightAttachment, XmATTACH_FORM,
                XmNrightOffset, 8,
                XmNtopAttachment, XmATTACH_FORM,
                XmNtopOffset, 8,
                XmNbottomAttachment, XmATTACH_WIDGET,
                XmNbottomWidget, close,
                XmNbottomOffset, 8,
                NULL);
  XtManageChild(hist_list);
  XtAddCallback(hist_list, XmNbrowseSelectionCallback, SelectCB, NULL);
  XtAddCallback(hist_list, XmNdefaultActionCallback, DefaultCB, NULL);

  for (i = 0; i < nhist; i++)
    {
      xs = XmStringCreateLocalized(hist[i].text);
      XmListAddItemUnselected(hist_list, xs, 0);
      XmStringFree(xs);
    }

  XtVaSetValues(form, XmNcancelButton, close,
                XmNinitialFocus, XtParent(hist_list), NULL);
  Sensitize();
}

void
history_show(Widget parent)
{
  if (hist_dialog == NULL)
    Build(parent);
  XtManageChild(hist_dialog);
  if (nhist > 0 && Selected() < 0)
    {
      XmListSelectPos(hist_list, 1, False);
      Sensitize();
    }
  XmProcessTraversal(hist_list, XmTRAVERSE_CURRENT);
}
