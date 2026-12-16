/*
 * WheelScroll.c - the mouse wheel scrolls CDE applications' scrolled areas.
 *
 * Motif scrolls with the wheel only over its own text, list and scroll
 * bar widgets.  Anywhere else in a scrolled area (a dialog's controls,
 * Help windows, drawing areas) the wheel did nothing unless the pointer
 * was on the scroll bar itself.
 *
 * Every application that calls DtInitialize() (and every Help window)
 * looks at wheel clicks (buttons 4 and 5; 6 and 7 tilt sideways) before
 * Xt hands them to a widget.  From the widget under the pointer it goes
 * up the widget tree to the nearest scroll bar that can move: a scrolled
 * window's, or one a parent widget keeps beside its content (Help's
 * display area).  It moves that scroll bar as its arrows would, three
 * steps (a page with Shift), and tells the application as a scroll bar
 * change.  Widgets that scroll with the wheel themselves (text, lists,
 * scroll bars, spin boxes, terminals) are left alone, as is the click
 * when nothing can scroll.
 *
 * DT_NO_WHEEL_SCROLL set turns it off.
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 */

#include <stdlib.h>
#include <string.h>

#include <X11/Xlib.h>
#include <X11/IntrinsicP.h>
#include <X11/CoreP.h>
#include <Xm/Xm.h>
#include <Xm/ScrollBar.h>
#include <Xm/ScrolledW.h>

#ifndef Button6
#define Button6 6
#endif
#ifndef Button7
#define Button7 7
#endif

static Display            *ws_dpy;
static XtEventDispatchProc ws_prev_press, ws_prev_release;
static unsigned            ws_eaten;	/* buttons whose release is ours */

/* Widget classes that already scroll with the wheel, or use it. */
static const char *const ws_own[] = {
    "XmText", "XmList", "XmScrollBar", "XmSpinBox", "XmSimpleSpinBox",
    "XmComboBox", "DtTermPrim", NULL
};

static Boolean
OwnWheel(Widget w)
{
    WidgetClass c;
    int i;

    for (c = XtClass(w); c; c = c->core_class.superclass)
        for (i = 0; ws_own[i]; i++)
            if (c->core_class.class_name &&
                strcmp(c->core_class.class_name, ws_own[i]) == 0)
                return True;
    return False;
}

/* A scroll bar that is shown, sensitive and has room to move. */
static Boolean
Movable(Widget sb)
{
    int min = 0, max = 0, size = 0;

    if (!sb || !XmIsScrollBar(sb) || !XtIsManaged(sb) ||
        !XtIsRealized(sb) || !XtIsSensitive(sb))
        return False;
    XtVaGetValues(sb, XmNminimum, &min, XmNmaximum, &max,
                  XmNsliderSize, &size, NULL);
    return max - min > size;
}

static Boolean
Vertical(Widget sb)
{
    unsigned char o = XmVERTICAL;

    XtVaGetValues(sb, XmNorientation, &o, NULL);
    return o == XmVERTICAL;
}

/* The scroll bar the wheel moves for widget w, or NULL. */
static Widget
FindBar(Widget w, Boolean horiz)
{
    Widget sb;
    Cardinal i;

    for (; w && !XtIsShell(w); w = XtParent(w))
    {
        if (OwnWheel(w))
            return NULL;
        if (XmIsScrolledWindow(w))
        {
            sb = NULL;
            XtVaGetValues(w, horiz ? XmNhorizontalScrollBar
                                   : XmNverticalScrollBar, &sb, NULL);
            if (Movable(sb))
                return sb;
            continue;
        }
        if (XtIsComposite(w))
        {
            CompositeWidget cw = (CompositeWidget) w;

            for (i = 0; i < cw->composite.num_children; i++)
            {
                sb = cw->composite.children[i];
                if (XmIsScrollBar(sb) && Movable(sb) &&
                    Vertical(sb) == !horiz)
                    return sb;
            }
        }
    }
    return NULL;
}

/* Moves sb by three steps or a page; False if it was already at the end. */
static Boolean
Move(Widget sb, int dir, Boolean page)
{
    int value, size, inc, pinc, min, max, v, step;
    XmScrollBarCallbackStruct cb;
    String name;

    XmScrollBarGetValues(sb, &value, &size, &inc, &pinc);
    XtVaGetValues(sb, XmNminimum, &min, XmNmaximum, &max, NULL);
    if (inc < 1)
        inc = 1;
    if (pinc < 1)
        pinc = size > 1 ? size : 1;
    step = page ? pinc : 3 * inc;
    /* Motif's automatic scrolled windows step by a large part of the
     * view (their arrows jump); a wheel click moves a fifth of it. */
    if (!page && step > size / 2)
    {
        step = size / 5;
        if (inc <= size / 2 && step < inc)
            step = inc;
        if (step < 1)
            step = 1;
    }
    if (step > pinc)
        step = pinc;
    v = value + dir * step;
    if (v > max - size)
        v = max - size;
    if (v < min)
        v = min;
    if (v == value)
        return False;
    /* As the arrows do: the new value, then the application is told
     * (by the value-changed callbacks when it has no arrow ones). */
    XmScrollBarSetValues(sb, v, size, inc, pinc, False);
    memset(&cb, 0, sizeof(cb));
    name = dir < 0 ? XmNdecrementCallback : XmNincrementCallback;
    cb.reason = dir < 0 ? XmCR_DECREMENT : XmCR_INCREMENT;
    if (XtHasCallbacks(sb, name) != XtCallbackHasSome)
    {
        name = XmNvalueChangedCallback;
        cb.reason = XmCR_VALUE_CHANGED;
    }
    cb.value = v;
    XtCallCallbacks(sb, name, &cb);
    return True;
}

static Boolean
Wheel(XButtonEvent *ev)
{
    Widget w, sb;
    Boolean horiz;
    int dir;

    switch (ev->button)
    {
    case Button4: dir = -1; horiz = False; break;
    case Button5: dir =  1; horiz = False; break;
    case Button6: dir = -1; horiz = True;  break;
    case Button7: dir =  1; horiz = True;  break;
    default: return False;
    }
    if (ev->state & (ControlMask | Mod1Mask))
        return False;
    w = XtWindowToWidget(ev->display, ev->window);
    if (!w)
        return False;
    sb = FindBar(w, horiz);
    /* A wheel over a sideways-only area moves it sideways. */
    if (!sb && !horiz && !FindBar(w, False))
        sb = FindBar(w, True);
    if (!sb)
        return False;
    Move(sb, dir, (ev->state & ShiftMask) != 0);
    return True;
}

static Boolean
DispatchPress(XEvent *ev)
{
    if (ev->xbutton.button < 32 && Wheel(&ev->xbutton))
    {
        ws_eaten |= 1u << ev->xbutton.button;
        return True;
    }
    return (*ws_prev_press)(ev);
}

static Boolean
DispatchRelease(XEvent *ev)
{
    unsigned bit = ev->xbutton.button < 32 ? 1u << ev->xbutton.button : 0;

    if (ws_eaten & bit)
    {
        ws_eaten &= ~bit;
        return True;
    }
    return (*ws_prev_release)(ev);
}

/* Called by DtInitialize and Help's display area; once per process. */
void
_DtWheelScrollInitialize(Widget w)
{
    Display *dpy;

    if (!w || ws_dpy || getenv("DT_NO_WHEEL_SCROLL"))
        return;
    dpy = XtDisplay(w);
    ws_dpy = dpy;
    ws_prev_press = XtSetEventDispatcher(dpy, ButtonPress, DispatchPress);
    ws_prev_release = XtSetEventDispatcher(dpy, ButtonRelease,
                                           DispatchRelease);
}
