/*
 * Clanker: the calculator's Units mode (length, mass, volume, area,
 * speed, temperature, data, time).
 * Opened from the Mode list or the keypad's right-click menu (motif.c).
 * Messages: set 6 of dtcalc.msg.
 *
 * One window, built on first use and reused after: a Category menu,
 * a value, a From and a To unit, and the result, which follows every
 * keystroke and menu change.  Unit names and factors match the
 * desktop Search's converter (dtstyle/search.c).
 *
 * Every unit is converted through its category's base unit:
 *   base  = (value + offset) * factor
 *   value = base / factor - offset
 * The offset is zero except for temperatures (base: kelvin).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <float.h>
#include <Xm/Xm.h>
#include <Xm/Form.h>
#include <Xm/Label.h>
#include <Xm/TextF.h>
#include <Xm/PushB.h>
#include <Xm/RowColumn.h>
#include "calctool.h"
#include "extramodes.h"

enum { C_LENGTH, C_MASS, C_VOLUME, C_AREA, C_SPEED, C_TEMP, C_DATA,
       C_TIME, NCATS };

typedef struct {
  int         cat;
  int         msg;      /* message number in set 6 */
  const char *label;    /* default label */
  const char *sym;      /* symbol shown after the result */
  double      factor;   /* size of one unit in the base unit */
  double      offset;   /* added before scaling (temperatures) */
} Unit;

static const Unit units[] = {
  /* length, in meters */
  { C_LENGTH, 20, "Millimeter (mm)",     "mm",   0.001, 0 },
  { C_LENGTH, 21, "Centimeter (cm)",     "cm",   0.01, 0 },
  { C_LENGTH, 22, "Meter (m)",           "m",    1, 0 },
  { C_LENGTH, 23, "Kilometer (km)",      "km",   1000, 0 },
  { C_LENGTH, 24, "Inch (in)",           "in",   0.0254, 0 },
  { C_LENGTH, 25, "Foot (ft)",           "ft",   0.3048, 0 },
  { C_LENGTH, 26, "Yard (yd)",           "yd",   0.9144, 0 },
  { C_LENGTH, 27, "Mile (mi)",           "mi",   1609.344, 0 },
  { C_LENGTH, 28, "Nautical mile (nmi)", "nmi",  1852, 0 },
  /* mass, in grams */
  { C_MASS, 30, "Milligram (mg)",        "mg",   0.001, 0 },
  { C_MASS, 31, "Gram (g)",              "g",    1, 0 },
  { C_MASS, 32, "Kilogram (kg)",         "kg",   1000, 0 },
  { C_MASS, 33, "Tonne (t)",             "t",    1e6, 0 },
  { C_MASS, 34, "Ounce (oz)",            "oz",   28.349523125, 0 },
  { C_MASS, 35, "Pound (lb)",            "lb",   453.59237, 0 },
  { C_MASS, 36, "Stone (st)",            "st",   6350.29318, 0 },
  { C_MASS, 37, "US ton",                "US ton", 907184.74, 0 },
  /* volume, in liters */
  { C_VOLUME, 40, "Milliliter (ml)",     "ml",   0.001, 0 },
  { C_VOLUME, 41, "Liter (l)",           "l",    1, 0 },
  { C_VOLUME, 42, "Cubic meter (m3)",    "m3",   1000, 0 },
  { C_VOLUME, 43, "US teaspoon (tsp)",   "tsp",  0.00492892159375, 0 },
  { C_VOLUME, 44, "US tablespoon (tbsp)", "tbsp", 0.01478676478125, 0 },
  { C_VOLUME, 45, "US fluid ounce (fl oz)", "fl oz", 0.0295735295625, 0 },
  { C_VOLUME, 46, "US cup",              "cup",  0.2365882365, 0 },
  { C_VOLUME, 47, "US pint (pt)",        "pt",   0.473176473, 0 },
  { C_VOLUME, 48, "US quart (qt)",       "qt",   0.946352946, 0 },
  { C_VOLUME, 49, "US gallon (gal)",     "gal",  3.785411784, 0 },
  { C_VOLUME, 50, "Imperial pint",       "imp pt",  0.56826125, 0 },
  { C_VOLUME, 51, "Imperial gallon",     "imp gal", 4.54609, 0 },
  { C_VOLUME, 52, "Cubic foot (ft3)",    "ft3",  28.316846592, 0 },
  /* area, in square meters */
  { C_AREA, 55, "Square centimeter (cm2)", "cm2", 1e-4, 0 },
  { C_AREA, 56, "Square meter (m2)",     "m2",   1, 0 },
  { C_AREA, 57, "Hectare (ha)",          "ha",   1e4, 0 },
  { C_AREA, 58, "Square kilometer (km2)", "km2", 1e6, 0 },
  { C_AREA, 59, "Square inch (in2)",     "in2",  0.00064516, 0 },
  { C_AREA, 60, "Square foot (ft2)",     "ft2",  0.09290304, 0 },
  { C_AREA, 61, "Square yard (yd2)",     "yd2",  0.83612736, 0 },
  { C_AREA, 62, "Acre (ac)",             "ac",   4046.8564224, 0 },
  { C_AREA, 63, "Square mile (mi2)",     "mi2",  2589988.110336, 0 },
  /* speed, in meters per second */
  { C_SPEED, 65, "Meters per second (m/s)", "m/s", 1, 0 },
  { C_SPEED, 66, "Kilometers per hour (km/h)", "km/h", 1 / 3.6, 0 },
  { C_SPEED, 67, "Miles per hour (mph)", "mph",  0.44704, 0 },
  { C_SPEED, 68, "Knot (kn)",            "kn",   1852.0 / 3600.0, 0 },
  { C_SPEED, 69, "Feet per second (ft/s)", "ft/s", 0.3048, 0 },
  /* temperature, in kelvin */
  { C_TEMP, 70, "Celsius (C)",           "C",    1, 273.15 },
  { C_TEMP, 71, "Fahrenheit (F)",        "F",    5.0 / 9.0, 459.67 },
  { C_TEMP, 72, "Kelvin (K)",            "K",    1, 0 },
  /* data, in bytes */
  { C_DATA, 75, "Bit (bit)",             "bit",  0.125, 0 },
  { C_DATA, 76, "Byte (B)",              "B",    1, 0 },
  { C_DATA, 77, "Kilobyte (kB)",         "kB",   1e3, 0 },
  { C_DATA, 78, "Megabyte (MB)",         "MB",   1e6, 0 },
  { C_DATA, 79, "Gigabyte (GB)",         "GB",   1e9, 0 },
  { C_DATA, 80, "Terabyte (TB)",         "TB",   1e12, 0 },
  { C_DATA, 81, "Kibibyte (KiB)",        "KiB",  1024.0, 0 },
  { C_DATA, 82, "Mebibyte (MiB)",        "MiB",  1048576.0, 0 },
  { C_DATA, 83, "Gibibyte (GiB)",        "GiB",  1073741824.0, 0 },
  { C_DATA, 84, "Tebibyte (TiB)",        "TiB",  1099511627776.0, 0 },
  /* time, in seconds */
  { C_TIME, 85, "Millisecond (ms)",      "ms",   0.001, 0 },
  { C_TIME, 86, "Second (s)",            "s",    1, 0 },
  { C_TIME, 87, "Minute (min)",          "min",  60, 0 },
  { C_TIME, 88, "Hour (h)",              "h",    3600, 0 },
  { C_TIME, 89, "Day (d)",               "d",    86400, 0 },
  { C_TIME, 90, "Week (wk)",             "wk",   604800, 0 },
  { C_TIME, 91, "Year (365.25 d)",       "yr",   31557600, 0 }
};
#define NUNITS ((int) (sizeof(units) / sizeof(units[0])))
#define MAXPER 16        /* most units in one category */

static const struct {
  int         msg;
  const char *label;
  const char *from;     /* symbols picked when the category is chosen */
  const char *to;
} cats[NCATS] = {
  { 10, "Length",      "km",  "mi"  },
  { 11, "Mass",        "kg",  "lb"  },
  { 12, "Volume",      "l",   "gal" },
  { 13, "Area",        "m2",  "ft2" },
  { 14, "Speed",       "km/h", "mph" },
  { 15, "Temperature", "C",   "F"   },
  { 16, "Data",        "GB",  "MiB" },
  { 17, "Time",        "h",   "s"   }
};

static Widget units_dialog = NULL;
static Widget value_w, result_w, from_om, to_om;
static Widget from_btn[MAXPER], to_btn[MAXPER];
static int    cur_cat = C_LENGTH;
static int    cur_from = 0, cur_to = 0;   /* indexes into units[] */
static int    cat_units[MAXPER];          /* units[] index per menu slot */
static int    cat_count = 0;

static char *
Msg(int n, const char *s)
{
  return GETMESSAGE(6, n, (char *) s);
}

static int
Slot(int unit)
{
  int i;

  for (i = 0; i < cat_count; i++)
    if (cat_units[i] == unit)
      return i;
  return 0;
}

static int
FindSym(int cat, const char *sym)
{
  int i;

  for (i = 0; i < NUNITS; i++)
    if (units[i].cat == cat && strcmp(units[i].sym, sym) == 0)
      return i;
  return -1;
}

/* Parse the value field.  Returns False for empty or invalid input. */
static Boolean
ParseValue(const char *s, double *out)
{
  char   buf[128];
  char  *end;
  double v;
  int    n = 0;

  if (s == NULL)
    return False;
  while (isspace((unsigned char) *s))
    s++;
  /* Copy, dropping digit-group spaces and underscores ("1 000", "1_000") */
  for (; *s && n < (int) sizeof(buf) - 1; s++)
    if (*s != '_' && !isspace((unsigned char) *s))
      buf[n++] = *s;
  if (*s != '\0' || n == 0)
    return False;
  buf[n] = '\0';
  v = strtod(buf, &end);
  if (end == buf || *end != '\0')
    {
      /* Accept "1,5" in the C locale and "1.5" where the decimal
       * point is a comma: swap a lone separator and try again.  */
      char *c = strchr(buf, ','), *d = strchr(buf, '.');

      if ((c == NULL) == (d == NULL) || strchr((c ? c : d) + 1, *(c ? c : d)))
        return False;
      if (c)
        *c = '.';
      else
        *d = ',';
      v = strtod(buf, &end);
      if (end == buf || *end != '\0')
        return False;
    }
  if (v != v || v > DBL_MAX || v < -DBL_MAX)
    return False;
  *out = v;
  return True;
}

static void
Update(void)
{
  char        *text;
  char         buf[96];
  double       v, base, out;
  const Unit  *f = &units[cur_from], *t = &units[cur_to];

  buf[0] = '\0';
  text = XmTextFieldGetString(value_w);
  if (ParseValue(text, &v))
    {
      base = (v + f->offset) * f->factor;
      out = base / t->factor - t->offset;
      if (out == out && out <= DBL_MAX && out >= -DBL_MAX &&
          !(f->cat == C_TEMP && base < 0))
        {
          if (f->cat == C_TEMP && out > -1e-9 && out < 1e-9)
            out = 0;    /* 32 F -> 0 C, not -5.7e-14 */
          out += 0.0;   /* no "-0" */
          sprintf(buf, "%.10g %s", out, t->sym);   /* at most ~30 chars */
        }
    }
  XtFree(text);
  XmTextFieldSetString(result_w, buf);
}

static void
SetLabel(Widget w, const Unit *u)
{
  XmString xs = XmStringCreateLocalized(Msg(u->msg, u->label));

  XtVaSetValues(w, XmNlabelString, xs, NULL);
  XmStringFree(xs);
}

static void
ShowMenus(void)
{
  XtVaSetValues(from_om, XmNmenuHistory, from_btn[Slot(cur_from)], NULL);
  XtVaSetValues(to_om, XmNmenuHistory, to_btn[Slot(cur_to)], NULL);
}

static void
SetCategory(int cat)
{
  int i, n = 0, f, t;

  cur_cat = cat;
  for (i = 0; i < NUNITS && n < MAXPER; i++)
    if (units[i].cat == cat)
      cat_units[n++] = i;
  cat_count = n;
  for (i = 0; i < MAXPER; i++)
    {
      if (i < n)
        {
          SetLabel(from_btn[i], &units[cat_units[i]]);
          SetLabel(to_btn[i], &units[cat_units[i]]);
          XtManageChild(from_btn[i]);
          XtManageChild(to_btn[i]);
        }
      else
        {
          XtUnmanageChild(from_btn[i]);
          XtUnmanageChild(to_btn[i]);
        }
    }
  f = FindSym(cat, cats[cat].from);
  t = FindSym(cat, cats[cat].to);
  cur_from = f >= 0 ? f : cat_units[0];
  cur_to = t >= 0 ? t : cat_units[n > 1 ? 1 : 0];
  ShowMenus();
  Update();
}

static void
CategoryCB(Widget w, XtPointer client, XtPointer call)
{
  int cat = (int) (long) client;

  if (cat >= 0 && cat < NCATS && cat != cur_cat)
    SetCategory(cat);
}

static void
FromCB(Widget w, XtPointer client, XtPointer call)
{
  int slot = (int) (long) client;

  if (slot >= 0 && slot < cat_count)
    {
      cur_from = cat_units[slot];
      Update();
    }
}

static void
ToCB(Widget w, XtPointer client, XtPointer call)
{
  int slot = (int) (long) client;

  if (slot >= 0 && slot < cat_count)
    {
      cur_to = cat_units[slot];
      Update();
    }
}

static void
ValueCB(Widget w, XtPointer client, XtPointer call)
{
  Update();
}

static void
SwapCB(Widget w, XtPointer client, XtPointer call)
{
  int t = cur_from;

  cur_from = cur_to;
  cur_to = t;
  ShowMenus();
  Update();
}

static void
CloseCB(Widget w, XtPointer client, XtPointer call)
{
  XtUnmanageChild(units_dialog);
}

/* An option menu with no label of its own; its buttons go in *btns. */
static Widget
MakeOption(Widget form, const char *name, Widget *btns, int nbtns,
           XtCallbackProc cb)
{
  Widget   pulldown, om, lbl;
  Arg      args[2];
  int      i;
  char     bname[16];

  pulldown = XmCreatePulldownMenu(form, (char *) name, NULL, 0);
  XtSetArg(args[0], XmNsubMenuId, pulldown);
  om = XmCreateOptionMenu(form, (char *) name, args, 1);
  for (i = 0; i < nbtns; i++)
    {
      sprintf(bname, "b%d", i);
      btns[i] = XmCreatePushButton(pulldown, bname, NULL, 0);
      XtAddCallback(btns[i], XmNactivateCallback, cb, (XtPointer) (long) i);
    }
  lbl = XmOptionLabelGadget(om);
  if (lbl != NULL)
    XtUnmanageChild(lbl);
  return om;
}

/* A right-aligned label in the left column, level with ctl. */
static void
RowLabel(Widget form, const char *name, int msg, const char *text, Widget ctl)
{
  XmString xs = XmStringCreateLocalized(Msg(msg, text));

  XtVaCreateManagedWidget(name, xmLabelWidgetClass, form,
                          XmNlabelString, xs,
                          XmNalignment, XmALIGNMENT_END,
                          XmNleftAttachment, XmATTACH_FORM,
                          XmNleftOffset, 8,
                          XmNrightAttachment, XmATTACH_POSITION,
                          XmNrightPosition, 28,
                          XmNtopAttachment, XmATTACH_OPPOSITE_WIDGET,
                          XmNtopWidget, ctl,
                          XmNbottomAttachment, XmATTACH_OPPOSITE_WIDGET,
                          XmNbottomWidget, ctl,
                          NULL);
  XmStringFree(xs);
}

/* Attach a control to the right column, below above (or the form). */
static void
Place(Widget ctl, Widget above, Boolean stretch)
{
  XtVaSetValues(ctl,
                XmNleftAttachment, XmATTACH_POSITION,
                XmNleftPosition, 30,
                XmNtopAttachment, above ? XmATTACH_WIDGET : XmATTACH_FORM,
                XmNtopOffset, 6,
                NULL);
  if (above)
    XtVaSetValues(ctl, XmNtopWidget, above, NULL);
  if (stretch)
    XtVaSetValues(ctl, XmNrightAttachment, XmATTACH_FORM,
                  XmNrightOffset, 8, NULL);
  XtManageChild(ctl);
}

static void
Build(Widget parent)
{
  Widget   form, cat_om, swap, close;
  Widget   cat_btn[NCATS];
  Arg      args[4];
  XmString xs;
  int      i;

  xs = XmStringCreateLocalized(Msg(1, "Units"));
  XtSetArg(args[0], XmNdialogTitle, xs);
  XtSetArg(args[1], XmNautoUnmanage, False);
  XtSetArg(args[2], XmNfractionBase, 100);
  XtSetArg(args[3], XmNresizePolicy, XmRESIZE_GROW);
  form = XmCreateFormDialog(parent, "unitsMode", args, 4);
  XmStringFree(xs);
  units_dialog = form;

  cat_om = MakeOption(form, "category", cat_btn, NCATS, CategoryCB);
  for (i = 0; i < NCATS; i++)
    {
      xs = XmStringCreateLocalized(Msg(cats[i].msg, cats[i].label));
      XtVaSetValues(cat_btn[i], XmNlabelString, xs, NULL);
      XmStringFree(xs);
    }
  XtManageChildren(cat_btn, NCATS);
  Place(cat_om, NULL, False);
  RowLabel(form, "categoryLabel", 2, "Category:", cat_om);

  value_w = XtVaCreateWidget("value", xmTextFieldWidgetClass, form,
                             XmNcolumns, 20, XmNmaxLength, 60, NULL);
  Place(value_w, cat_om, True);
  RowLabel(form, "valueLabel", 3, "Value:", value_w);

  from_om = MakeOption(form, "from", from_btn, MAXPER, FromCB);
  Place(from_om, value_w, False);
  RowLabel(form, "fromLabel", 4, "From:", from_om);

  to_om = MakeOption(form, "to", to_btn, MAXPER, ToCB);
  Place(to_om, from_om, False);
  RowLabel(form, "toLabel", 5, "To:", to_om);

  result_w = XtVaCreateWidget("result", xmTextFieldWidgetClass, form,
                              XmNcolumns, 20,
                              XmNeditable, False,
                              XmNcursorPositionVisible, False,
                              XmNtraversalOn, False,
                              NULL);
  Place(result_w, to_om, True);
  RowLabel(form, "resultLabel", 6, "Result:", result_w);

  xs = XmStringCreateLocalized(Msg(7, "Swap"));
  swap = XtVaCreateManagedWidget("swap", xmPushButtonWidgetClass, form,
                                 XmNlabelString, xs,
                                 XmNtopAttachment, XmATTACH_WIDGET,
                                 XmNtopWidget, result_w,
                                 XmNtopOffset, 12,
                                 XmNleftAttachment, XmATTACH_POSITION,
                                 XmNleftPosition, 10,
                                 XmNrightAttachment, XmATTACH_POSITION,
                                 XmNrightPosition, 45,
                                 XmNbottomAttachment, XmATTACH_FORM,
                                 XmNbottomOffset, 8,
                                 NULL);
  XmStringFree(xs);
  XtAddCallback(swap, XmNactivateCallback, SwapCB, NULL);

  xs = XmStringCreateLocalized(Msg(8, "Close"));
  close = XtVaCreateManagedWidget("close", xmPushButtonWidgetClass, form,
                                  XmNlabelString, xs,
                                  XmNtopAttachment, XmATTACH_WIDGET,
                                  XmNtopWidget, result_w,
                                  XmNtopOffset, 12,
                                  XmNleftAttachment, XmATTACH_POSITION,
                                  XmNleftPosition, 55,
                                  XmNrightAttachment, XmATTACH_POSITION,
                                  XmNrightPosition, 90,
                                  XmNbottomAttachment, XmATTACH_FORM,
                                  XmNbottomOffset, 8,
                                  NULL);
  XmStringFree(xs);
  XtAddCallback(close, XmNactivateCallback, CloseCB, NULL);

  XtVaSetValues(form, XmNcancelButton, close,
                XmNinitialFocus, value_w, NULL);
  XtAddCallback(value_w, XmNvalueChangedCallback, ValueCB, NULL);

  XtVaSetValues(cat_om, XmNmenuHistory, cat_btn[C_LENGTH], NULL);
  cur_cat = -1;
  SetCategory(C_LENGTH);
}

void
units_show(Widget parent)
{
  if (units_dialog == NULL)
    Build(parent);
  XtManageChild(units_dialog);
  XmProcessTraversal(value_w, XmTRAVERSE_CURRENT);
}
