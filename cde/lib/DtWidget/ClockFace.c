/*
 * ClockFace.c - a square analog clock for the login and lock screens;
 * see <Dt/ClockFaceP.h>.
 *
 * It looks like the Front Panel clock (the Fpclock face with dtwm's
 * filled hands) at any size: a bevelled square in the widget's
 * background, light hour marks and hands in the foreground color.
 *
 * Integer arithmetic only, with a table of sines: no libm, and nothing
 * slow on machines without a floating-point unit.  The picture is drawn
 * into a pixmap once a minute and copied on Expose.
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 */
#ifdef HAVE_CONFIG_H
#include <cde_config.h>
#endif

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <X11/Xlib.h>
#include <Xm/Xm.h>
#include <Xm/DrawingA.h>
#include <Xm/XmP.h>
#include <Xm/DrawP.h>
#include <Dt/ClockFaceP.h>

typedef struct
{
    Widget        w;
    XtIntervalId  timer;
    Pixmap        pm;		/* the drawn face, or None */
    int           size;		/* its side */
    int           shown;	/* hour * 60 + minute drawn in pm */
    GC            gc;
} ClockFace;

/* sin(i * 6 degrees) * 1024, i = 0..15; the rest by symmetry */
static const short sine[16] = {
    0, 107, 213, 316, 416, 512, 602, 685, 761, 828, 887, 935, 974, 1002,
    1018, 1024
};

/* sin and cos of i sixtieths of a turn, clockwise from 12, times 1024 */
static int
Sin60(int i)
{
    i %= 60;
    if (i < 0)
        i += 60;
    if (i <= 15)
        return sine[i];
    if (i <= 30)
        return sine[30 - i];
    if (i <= 45)
        return -sine[i - 30];
    return -sine[60 - i];
}

static int
Cos60(int i)
{
    return Sin60(i + 15);
}

/* n * s / 1024, rounded */
static int
Scale(int n, int s)
{
    long v = (long) n * s;

    return (int) (v >= 0 ? (v + 512) / 1024 : -((-v + 512) / 1024));
}

static int
Now(void)
{
    time_t     t = time(NULL);
    struct tm *tm = localtime(&t);

    return tm ? tm->tm_hour * 60 + tm->tm_min : 0;
}

/* A filled hand: its tip at length, its base half_width either side of
 * the center (the shape dtwm's Front Panel clock draws). */
static void
Hand(Display *dpy, Drawable d, GC gc, int cx, int cy, int pos,
     int length, int half_width)
{
    XPoint p[3];
    int    s = Sin60(pos), c = Cos60(pos);
    int    ws = Scale(half_width, s), wc = Scale(half_width, c);

    p[0].x = cx + Scale(length, s);
    p[0].y = cy - Scale(length, c);
    p[1].x = cx - (ws + wc);
    p[1].y = cy + (wc - ws);
    p[2].x = cx - (ws - wc);
    p[2].y = cy + (wc + ws);
    XFillPolygon(dpy, d, gc, p, 3, Convex, CoordModeOrigin);
}

static void
Render(ClockFace *cf, int width, int height)
{
    Widget   w = cf->w;
    Display *dpy = XtDisplay(w);
    Pixel    bg, fg, top, bottom;
    int      size = width < height ? width : height;
    int      m, edge, r, cx, cy, i, now, mark, len;

    if (size < 16)
        return;
    if (cf->pm != None && cf->size != size)
    {
        XFreePixmap(dpy, cf->pm);
        cf->pm = None;
    }
    if (cf->pm == None)
    {
        cf->pm = XCreatePixmap(dpy, XtWindow(w), size, size,
                               DefaultDepthOfScreen(XtScreen(w)));
        cf->size = size;
    }
    if (!cf->gc)
        cf->gc = XCreateGC(dpy, cf->pm, 0, NULL);

    XtVaGetValues(w, XmNbackground, &bg, XmNforeground, &fg,
                  XmNtopShadowColor, &top, XmNbottomShadowColor, &bottom,
                  NULL);

    /* the square plate, raised like the Front Panel's */
    XSetForeground(dpy, cf->gc, bg);
    XFillRectangle(dpy, cf->pm, cf->gc, 0, 0, size, size);
    m = size / 16;
    edge = size / 64 + 1;
    {
        GC tgc = XCreateGC(dpy, cf->pm, 0, NULL), bgc;

        bgc = XCreateGC(dpy, cf->pm, 0, NULL);
        XSetForeground(dpy, tgc, top);
        XSetForeground(dpy, bgc, bottom);
        XmeDrawShadows(dpy, cf->pm, tgc, bgc, m, m, size - 2 * m,
                       size - 2 * m, edge, XmSHADOW_OUT);
        XFreeGC(dpy, tgc);
        XFreeGC(dpy, bgc);
    }

    cx = cy = size / 2;
    r = size / 2 - m - edge - size / 32;

    /* hour marks, longer at 12, 3, 6 and 9 */
    XSetForeground(dpy, cf->gc, top);
    XSetLineAttributes(dpy, cf->gc, size / 48 + 1, LineSolid, CapButt,
                       JoinMiter);
    for (i = 0; i < 60; i += 5)
    {
        len = (i % 15 == 0) ? r / 5 : r / 9;
        mark = r - len;
        XDrawLine(dpy, cf->pm, cf->gc,
                  cx + Scale(mark, Sin60(i)), cy - Scale(mark, Cos60(i)),
                  cx + Scale(r, Sin60(i)), cy - Scale(r, Cos60(i)));
    }
    XSetLineAttributes(dpy, cf->gc, 0, LineSolid, CapButt, JoinMiter);

    /* the hands: minute, then the hour hand over it */
    now = Now();
    XSetForeground(dpy, cf->gc, fg);
    Hand(dpy, cf->pm, cf->gc, cx, cy, now % 60, r * 7 / 8, r / 14 + 1);
    Hand(dpy, cf->pm, cf->gc, cx, cy, (now / 60 % 12) * 5 + now % 60 / 12,
         r * 9 / 16, r / 10 + 1);
    i = r / 16 + 1;
    XFillArc(dpy, cf->pm, cf->gc, cx - i, cy - i, 2 * i, 2 * i, 0, 360 * 64);

    cf->shown = now;
}

/* Draw (if the time or size changed) and show it centered. */
static void
Show(ClockFace *cf)
{
    Widget    w = cf->w;
    Dimension width, height;

    if (!XtIsRealized(w))
        return;
    XtVaGetValues(w, XmNwidth, &width, XmNheight, &height, NULL);
    if (cf->pm == None || cf->shown != Now() ||
        cf->size != (width < height ? width : height))
        Render(cf, width, height);
    if (cf->pm != None)
        XCopyArea(XtDisplay(w), cf->pm, XtWindow(w), cf->gc, 0, 0,
                  cf->size, cf->size, ((int) width - cf->size) / 2,
                  ((int) height - cf->size) / 2);
}

static void
Tick(XtPointer data, XtIntervalId *id)
{
    ClockFace        *cf = (ClockFace *) data;
    XWindowAttributes wa;
    time_t            t = time(NULL);
    struct tm        *tm = localtime(&t);

    /* just after the next minute starts */
    cf->timer = XtAppAddTimeOut(XtWidgetToApplicationContext(cf->w),
                                (unsigned long) (60 - (tm ? tm->tm_sec : 0))
                                * 1000 + 50, Tick, data);
    /* hidden (a lock screen not up): Expose draws it when it shows */
    if (XtIsRealized(cf->w) &&
        XGetWindowAttributes(XtDisplay(cf->w), XtWindow(cf->w), &wa) &&
        wa.map_state == IsViewable)
        Show(cf);
}

static void
ExposeCB(Widget w, XtPointer data, XtPointer call)
{
    XmDrawingAreaCallbackStruct *cb = (XmDrawingAreaCallbackStruct *) call;

    if (cb && cb->event && cb->event->type == Expose &&
        cb->event->xexpose.count != 0)
        return;
    Show((ClockFace *) data);
}

static void
ResizeCB(Widget w, XtPointer data, XtPointer call)
{
    ClockFace *cf = (ClockFace *) data;

    if (XtIsRealized(w))
        XClearArea(XtDisplay(w), XtWindow(w), 0, 0, 0, 0, True);
    (void) cf;
}

static void
DestroyCB(Widget w, XtPointer data, XtPointer call)
{
    ClockFace *cf = (ClockFace *) data;

    if (cf->timer)
        XtRemoveTimeOut(cf->timer);
    if (cf->pm != None)
        XFreePixmap(XtDisplay(w), cf->pm);
    if (cf->gc)
        XFreeGC(XtDisplay(w), cf->gc);
    XtFree((char *) cf);
}

Widget
_DtCreateClockFace(Widget parent, String name, ArgList args, Cardinal nargs)
{
    ClockFace *cf = (ClockFace *) XtCalloc(1, sizeof(ClockFace));
    Widget     w = XmCreateDrawingArea(parent, name, args, nargs);

    cf->w = w;
    cf->pm = None;
    cf->shown = -1;
    XtVaSetValues(w, XmNresizePolicy, XmRESIZE_NONE, XmNmarginWidth, 0,
                  XmNmarginHeight, 0, NULL);
    XtAddCallback(w, XmNexposeCallback, ExposeCB, (XtPointer) cf);
    XtAddCallback(w, XmNresizeCallback, ResizeCB, (XtPointer) cf);
    XtAddCallback(w, XmNdestroyCallback, DestroyCB, (XtPointer) cf);
    Tick((XtPointer) cf, NULL);
    return w;
}

Boolean
_DtClockFaceChosen(const char *file)
{
    FILE *fp = file ? fopen(file, "r") : NULL;
    char  word[16];
    Boolean clock = False;

    if (fp)
    {
        if (fscanf(fp, "%15s", word) == 1 && strcmp(word, "clock") == 0)
            clock = True;
        fclose(fp);
    }
    return clock;
}
