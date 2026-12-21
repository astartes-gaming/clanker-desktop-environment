/*
 * LivePalette.c - running CDE applications follow palette changes.
 *
 * CDE's color server changes the palette of running applications by
 * rewriting shared colormap cells, which works only on PseudoColor
 * displays.  On today's TrueColor displays a pixel is its color, so
 * applications kept the old palette until restarted.
 *
 * Settings > Color records the new palette as "*<screen>*ColorPalette"
 * in RESOURCE_MANAGER.  Every application that calls DtInitialize()
 * watches that property; when the palette changes it reads the palette
 * file, computes the color sets as the color server does (Motif's
 * color calculation), maps each old pixel of every color set to the new
 * one, and updates the color resources of all its widgets.  Pixmaps
 * drawn in the old colors (some icons) keep them.
 *
 * Does nothing on PseudoColor/GrayScale (the color server already
 * does it), without Motif 2's color object data, or with
 * DT_NO_LIVE_PALETTE set.
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/IntrinsicP.h>
#include <X11/CoreP.h>
#include <Xm/XmP.h>
#include <Xm/ColorObjP.h>
#include <Xm/LabelGP.h>
#include <Xm/CascadeBGP.h>

#include "DtSvcLock.h"

#ifndef CDE_DATA_TOP
#define CDE_DATA_TOP "/usr/dt"
#endif
#ifndef CDE_CONFIGURATION_TOP
#define CDE_CONFIGURATION_TOP "/etc/dt"
#endif

#define NSETS   XmCO_MAX_NUM_COLORS	/* 8 color sets */
#define NCOLORS (NSETS * 5)		/* bg fg ts bs sc */

static Display     *lp_dpy;
static int          lp_screen;
static char         lp_name[256];	/* current palette, "Name.dp" */
static Pixel        lp_old[NCOLORS];	/* the colors in use now */
static int          lp_have_old;
static XtEventDispatchProc lp_prev;
static int          lp_debug;		/* DT_LIVE_PALETTE_DEBUG */
static void       (*lp_hook)(const char *);	/* dtsession's color server */
static void       (*lp_colors_hook)(void);	/* dtwm: its own colors */
static const Pixel  *lp_to;		/* new colors, during lp_colors_hook */

/* The session manager's color server is told of a new palette first,
 * so that applications started afterwards get its colors. */
void
_DtLivePaletteSetHook(void (*hook)(const char *palette))
{
    lp_hook = hook;
}

void
_DtLivePaletteSetColorsHook(void (*hook)(void))
{
    lp_colors_hook = hook;
}

/* The resources of a widget that hold palette colors. */
static const char *const lp_resources[] = {
    XmNbackground, XmNforeground, XmNtopShadowColor, XmNbottomShadowColor,
    XmNselectColor, XmNarmColor, XmNtroughColor, XmNhighlightColor,
    XmNborderColor, "pixmapBackground", "pixmapForeground", NULL
};

/* "*0*ColorPalette:\tName.dp" from the resource database string. */
static int
PaletteName(char *db, char *out, size_t len)
{
    char key[32], *p, *e;

    snprintf(key, sizeof(key), "*%d*ColorPalette:", lp_screen);
    if (db == NULL || (p = strstr(db, key)) == NULL)
        return 0;
    p += strlen(key);
    p += strspn(p, " \t");
    e = p + strcspn(p, "\n");
    if (e == p || (size_t) (e - p) >= len)
        return 0;
    memcpy(out, p, e - p);
    out[e - p] = '\0';
    return 1;
}

static char *
ResourceString(void)
{
    Atom          type;
    int           format;
    unsigned long n, after;
    unsigned char *data = NULL;

    if (XGetWindowProperty(lp_dpy, RootWindow(lp_dpy, 0), XA_RESOURCE_MANAGER,
                           0, 1L << 20, False, XA_STRING, &type, &format,
                           &n, &after, &data) != Success)
        return NULL;
    return (char *) data;
}

/* The background colors of a palette file, as the color server reads
 * them (one color per line, up to NSETS). */
static int
ReadPalette(const char *name, XColor bg[NSETS])
{
    const char *dirs[3];
    char        path[1024], line[256], *home = getenv("HOME");
    FILE       *fp = NULL;
    int         i, n = 0;

    if (strchr(name, '/'))
        return 0;
    dirs[0] = home;
    dirs[1] = CDE_CONFIGURATION_TOP;
    dirs[2] = CDE_DATA_TOP;
    for (i = 0; i < 3 && fp == NULL; i++) {
        if (dirs[i] == NULL)
            continue;
        snprintf(path, sizeof(path), "%s%s/palettes/%s", dirs[i],
                 i == 0 ? "/.dt" : "", name);
        fp = fopen(path, "r");
    }
    if (fp == NULL)
        return 0;
    while (n < NSETS && fgets(line, sizeof(line), fp)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '!')
            break;
        if (line[0] && XParseColor(lp_dpy, DefaultColormap(lp_dpy, lp_screen),
                                   line, &bg[n]))
            n++;
    }
    fclose(fp);
    return n;
}

static Pixel
Alloc(XColor *c)
{
    XColor x = *c;

    x.flags = DoRed | DoGreen | DoBlue;
    if (!XAllocColor(lp_dpy, DefaultColormap(lp_dpy, lp_screen), &x))
        return BlackPixel(lp_dpy, lp_screen);
    return x.pixel;
}

/* New pixels for the palette, following the old sets' conventions:
 * black or white foregrounds and shadows stay so (dtsession's
 * foregroundColor and shadowPixmaps settings). */
static int
NewPixels(const char *name, Pixel out[NCOLORS])
{
    XColor bg[NSETS], fg, sc, ts, bs;
    XmColorProc calc = XmGetColorCalculation();
    Pixel black = BlackPixel(lp_dpy, lp_screen),
          white = WhitePixel(lp_dpy, lp_screen);
    int n, i;

    if ((n = ReadPalette(name, bg)) == 0)
        return 0;
    for (i = 0; i < NSETS; i++) {
        XColor *b = &bg[i < n ? i : n - 1];
        Pixel  *o = &lp_old[i * 5], *p = &out[i * 5];

        (*calc)(b, &fg, &sc, &ts, &bs);
        p[0] = Alloc(b);
        /* A black or white foreground stays black or white, but which
         * one follows the new background (Motif's calculation picks it
         * by brightness): white text on a light set was unreadable. */
        if (o[1] == black || o[1] == white)
            p[1] = ((int) fg.red + fg.green + fg.blue > 3 * 32768) ? white
                                                                    : black;
        else
            p[1] = Alloc(&fg);
        p[2] = (o[2] == white && o[3] == black) ? o[2] : Alloc(&ts);
        p[3] = (o[2] == white && o[3] == black) ? o[3] : Alloc(&bs);
        p[4] = Alloc(&sc);
    }
    return 1;
}

/* Which slot of a color set (background, foreground, top shadow,
 * bottom shadow, select) a resource takes its color from; -1: any. */
static int
Role(const char *res)
{
    if (strcmp(res, XmNbackground) == 0 || strcmp(res, XmNborderColor) == 0 ||
        strcmp(res, "pixmapBackground") == 0)
        return 0;
    if (strcmp(res, XmNforeground) == 0 || strcmp(res, "pixmapForeground") == 0)
        return 1;
    if (strcmp(res, XmNtopShadowColor) == 0)
        return 2;
    if (strcmp(res, XmNbottomShadowColor) == 0)
        return 3;
    if (strcmp(res, XmNselectColor) == 0 || strcmp(res, XmNarmColor) == 0 ||
        strcmp(res, XmNtroughColor) == 0)
        return 4;
    return -1;
}

/*
 * The old palette slot a widget color came from.  The same pixel can
 * stand for several slots (a white foreground and a set whose
 * background is white, black text and black shadows), so the slot is
 * looked for, in order: in the widget's own color set (found from its
 * background) with the resource's role; with that role in any set; in
 * the widget's set; anywhere.  Matching only by value turned text into
 * the background color of another set, and it vanished.
 *
 * Black and white are also what applications choose themselves (the
 * Help Viewer's white page): they are taken from the palette only in
 * the same role.  Taken from another role, the white page followed a
 * set's white text and turned black on a light palette.
 */
static int
Slot(const Pixel *from, Pixel v, int role, int set)
{
    int k;

    if (set >= 0 && role >= 0 && from[set * 5 + role] == v)
        return set * 5 + role;
    if (role >= 0)
        for (k = role; k < NCOLORS; k += 5)
            if (from[k] == v)
                return k;
    if (role >= 0 && lp_dpy &&
        (v == BlackPixel(lp_dpy, lp_screen) || v == WhitePixel(lp_dpy, lp_screen)))
        return -1;
    if (set >= 0)
        for (k = set * 5; k < set * 5 + 5; k++)
            if (from[k] == v)
                return k;
    for (k = 0; k < NCOLORS; k++)
        if (from[k] == v)
            return k;
    return -1;
}

/*
 * Which palette slot each of a widget's colors comes from, worked out
 * the first time its colors change and kept: a palette with fewer
 * distinct colors (BlackWhite) gives several slots the same pixel, and
 * telling them apart again from the pixels alone is not possible.
 */
#define LP_NRES 16
typedef struct {
    Widget      w;
    signed char slot[LP_NRES];	/* -1: not from the palette */
} LpSlots;

static LpSlots *lp_slots;
static int      lp_nslots, lp_maxslots;

static LpSlots *
FindSlots(Widget w)
{
    int i;

    for (i = 0; i < lp_nslots; i++)
        if (lp_slots[i].w == w)
            return &lp_slots[i];
    return NULL;
}

static void
ForgetSlots(Widget w, XtPointer client, XtPointer call)
{
    LpSlots *e = FindSlots(w);

    if (e)
        *e = lp_slots[--lp_nslots];
}

static LpSlots *
NewSlots(Widget w)
{
    int i;

    if (lp_nslots == lp_maxslots) {
        lp_maxslots = lp_maxslots ? 2 * lp_maxslots : 512;
        lp_slots = (LpSlots *) XtRealloc((char *) lp_slots,
                                         lp_maxslots * sizeof(LpSlots));
    }
    lp_slots[lp_nslots].w = w;
    for (i = 0; i < LP_NRES; i++)
        lp_slots[lp_nslots].slot[i] = -1;
    XtAddCallback(w, XtNdestroyCallback, ForgetSlots, NULL);
    return &lp_slots[lp_nslots++];
}

/* A widget's new colors, worked out before any widget is changed. */
typedef struct {
    Widget  w;
    int     n;
    String  res[16];
    Pixel   val[16];
} LpChange;

static LpChange *lp_changes;
static int       lp_nchanges, lp_maxchanges;

/* Pass 1: what each widget's colors become, from the colors it has now.
 * Nothing is changed yet: a manager passes its new colors on to its
 * gadgets, which must not then be translated again (a new pixel taken
 * for an old one left menu bar items in the old colors). */
static void
Collect(Widget w, const Pixel *from, const Pixel *to)
{
    Arg      args[16];
    Pixel    val[16];
    int      i, j, k, set = -1;
    Cardinal c;
    LpChange ch;
    LpSlots *e;

    if (w == NULL || w->core.being_destroyed)
        return;
    for (i = 0; lp_resources[i] && i < 16; i++) {
        val[i] = (Pixel) ~0UL;
        XtSetArg(args[i], (String) lp_resources[i], &val[i]);
    }
    XtGetValues(w, args, i);
    ch.w = w;
    ch.n = 0;
    if ((e = FindSlots(w)) == NULL) {
        /* The widget's color set: the one its background is from. */
        for (k = 0; k < NCOLORS; k += 5)
            if (val[0] != (Pixel) ~0UL && from[k] == val[0]) {
                set = k / 5;
                break;
            }
        e = NewSlots(w);
        for (j = 0; j < i; j++)
            if (val[j] != (Pixel) ~0UL) {
                e->slot[j] = Slot(from, val[j], Role(lp_resources[j]), set);
                if (lp_debug && e->slot[j] < 0)
                    fprintf(stderr,
                            "livepalette: %s %s=%06lx not in the palette\n",
                            XtName(w), lp_resources[j],
                            (unsigned long) val[j]);
            }
    }
    for (j = 0; j < i; j++) {
        if (val[j] == (Pixel) ~0UL || (k = e->slot[j]) < 0)
            continue;
        /* Changed by the application since: leave it alone, and stop
         * following the palette for it. */
        if (val[j] != from[k]) {
            e->slot[j] = -1;
            continue;
        }
        if (to[k] != val[j]) {
            ch.res[ch.n] = (String) lp_resources[j];
            ch.val[ch.n++] = to[k];
            if (lp_debug)
                fprintf(stderr, "livepalette: %s %s %06lx -> %06lx\n",
                        XtName(w), lp_resources[j],
                        (unsigned long) val[j], (unsigned long) to[k]);
        }
    }
    if (ch.n) {
        if (lp_nchanges == lp_maxchanges) {
            lp_maxchanges = lp_maxchanges ? 2 * lp_maxchanges : 256;
            lp_changes = (LpChange *) XtRealloc((char *) lp_changes,
                                     lp_maxchanges * sizeof(LpChange));
        }
        lp_changes[lp_nchanges++] = ch;
    }

    if (XtIsComposite(w)) {
        CompositeWidget cw = (CompositeWidget) w;

        for (c = 0; c < cw->composite.num_children; c++)
            Collect(cw->composite.children[c], from, to);
    }
    if (XtIsWidget(w))
        for (c = 0; c < w->core.num_popups; c++)
            Collect(w->core.popup_list[c], from, to);
}

/*
 * Motif's cascade button gadget (menu bar entries) fills itself with a
 * GC of its own that is made once and not when its background changes,
 * so the entries kept the old color around their labels.  Give it one
 * in the new background.  The old GC is not released: the gadget cache
 * that holds it can be shared by other entries.
 */
static void
FixCascadeGadget(Widget w)
{
    XGCValues v;

    if (!XmIsCascadeButtonGadget(w) || CBG_BackgroundGC(w) == NULL)
        return;
    if (XGetGCValues(lp_dpy, CBG_BackgroundGC(w), GCForeground, &v) &&
        v.foreground == LabG_Background(w))
        return;
    v.foreground = LabG_Background(w);
    v.background = LabG_Foreground(w);
    v.graphics_exposures = False;
    CBG_BackgroundGC(w) = XtGetGC(XtParent(w),
                                  GCForeground | GCBackground |
                                  GCGraphicsExposures, &v);
}

/* Pass 2: set the colors, parents before their children. */
static void
Apply(void)
{
    Arg args[16];
    int i, j;

    for (i = 0; i < lp_nchanges; i++) {
        Widget w = lp_changes[i].w;

        if (w->core.being_destroyed)
            continue;
        for (j = 0; j < lp_changes[i].n; j++)
            XtSetArg(args[j], lp_changes[i].res[j], lp_changes[i].val[j]);
        XtSetValues(w, args, lp_changes[i].n);
        FixCascadeGadget(w);
        /* Some widgets (CDE's icon gadgets without a shadow) redraw only
         * part of themselves on a color change: repaint all of it. */
        if (XtIsRealized(XtIsWidget(w) ? w : XtParent(w))) {
            if (XtIsWidget(w))
                XClearArea(lp_dpy, XtWindow(w), 0, 0, 0, 0, True);
            else if (XtIsRectObj(w))
                XClearArea(lp_dpy, XtWindow(XtParent(w)), w->core.x,
                           w->core.y, w->core.width, w->core.height, True);
        }
    }
}

static void
Recolor(Widget w, const Pixel *from, const Pixel *to)
{
    lp_nchanges = 0;
    Collect(w, from, to);
    Apply();
    lp_nchanges = 0;
}

/* Every top-level widget of this client: the windows of the X tree
 * that Xt knows (frames of the window manager are skipped).  Each
 * widget tree is recolored once, however many windows it has. */
#define LP_MAX_ROOTS 32
static Widget lp_done[LP_MAX_ROOTS];
static int    lp_ndone;

static void
RecolorWindows(Window win, const Pixel *from, const Pixel *to, int depth)
{
    Window   root, parent, *kids = NULL;
    unsigned n, i;
    Widget   w = XtWindowToWidget(lp_dpy, win);
    int      k;

    if (w) {
        while (XtParent(w))
            w = XtParent(w);
        for (k = 0; k < lp_ndone; k++)
            if (lp_done[k] == w)
                return;
        if (lp_ndone < LP_MAX_ROOTS)
            lp_done[lp_ndone++] = w;
        Recolor(w, from, to);
        return;
    }
    if (depth > 3 || !XQueryTree(lp_dpy, win, &root, &parent, &kids, &n))
        return;
    for (i = 0; i < n; i++)
        RecolorWindows(kids[i], from, to, depth + 1);
    if (kids)
        XFree(kids);
}

/* Windows may vanish while we look at them: ignore those errors
 * (the default handler would end the application). */
static int lp_errors;

Pixel
_DtLivePaletteMap(Pixel color, int role, Pixel bg)
{
    int k, set = -1;

    if (lp_to == NULL)
        return color;
    for (k = 0; k < NCOLORS; k += 5)
        if (lp_old[k] == bg) {
            set = k / 5;
            break;
        }
    k = Slot(lp_old, color, role, set);
    return (k < 0) ? color : lp_to[k];
}

/*
 * Motif's color object puts the palette into the application's resource
 * database when it starts ("*XmDialogShell*background" and so on, as
 * Pixel values), and widgets made later take their colors from there:
 * a dialog first opened after a change came up in the old palette.
 * Those values are given the new colors.
 */
typedef struct {
    XrmBinding *bindings;
    XrmQuark   *quarks;
    Pixel       pixel;
} LpDbEntry;

typedef struct {
    const Pixel *from, *to;
    LpDbEntry   *e;
    int          n, max;
} LpDbScan;

static Bool
ScanEntry(XrmDatabase *db, XrmBindingList bindings, XrmQuarkList quarks,
          XrmRepresentation *type, XrmValue *value, XPointer closure)
{
    LpDbScan *sc = (LpDbScan *) closure;
    Pixel v;
    int n, k;

    if (*type != XrmPermStringToQuark(XtRPixel) || value->addr == NULL ||
        value->size != sizeof(Pixel))
        return False;
    memcpy(&v, value->addr, sizeof(Pixel));
    for (n = 0; quarks[n] != NULLQUARK; n++)
        ;
    if (n == 0)
        return False;
    k = Slot(sc->from, v, Role(XrmQuarkToString(quarks[n - 1])), -1);
    if (k < 0 || sc->to[k] == v)
        return False;
    if (sc->n == sc->max) {
        sc->max = sc->max ? 2 * sc->max : 64;
        sc->e = (LpDbEntry *) XtRealloc((char *) sc->e,
                                        sc->max * sizeof(LpDbEntry));
    }
    sc->e[sc->n].bindings = (XrmBinding *) XtMalloc(n * sizeof(XrmBinding));
    sc->e[sc->n].quarks = (XrmQuark *) XtMalloc((n + 1) * sizeof(XrmQuark));
    memcpy(sc->e[sc->n].bindings, bindings, n * sizeof(XrmBinding));
    memcpy(sc->e[sc->n].quarks, quarks, (n + 1) * sizeof(XrmQuark));
    sc->e[sc->n++].pixel = sc->to[k];
    return False;			/* go on */
}

static void
UpdateDatabase(const Pixel *from, const Pixel *to)
{
    XrmDatabase db = XtScreenDatabase(ScreenOfDisplay(lp_dpy, lp_screen));
    XrmQuark    empty = NULLQUARK;
    XrmValue    value;
    LpDbScan    sc;
    int         k;

    if (db == NULL)
        return;
    memset(&sc, 0, sizeof(sc));
    sc.from = from;
    sc.to = to;
    /* Collected first: the database is not changed while it is read. */
    XrmEnumerateDatabase(db, &empty, &empty, XrmEnumAllLevels, ScanEntry,
                         (XPointer) &sc);
    for (k = 0; k < sc.n; k++) {
        value.size = sizeof(Pixel);
        value.addr = (XPointer) &sc.e[k].pixel;
        XrmQPutResource(&db, sc.e[k].bindings, sc.e[k].quarks,
                        XrmPermStringToQuark(XtRPixel), &value);
        XtFree((char *) sc.e[k].bindings);
        XtFree((char *) sc.e[k].quarks);
    }
    if (lp_debug)
        fprintf(stderr, "livepalette: %d resource database colors\n", sc.n);
    XtFree((char *) sc.e);
}

static int
IgnoreErrors(Display *d, XErrorEvent *e)
{
    lp_errors++;
    return 0;
}

static void
PaletteChanged(void)
{
    char *db = ResourceString(), name[256];
    Pixel to[NCOLORS];

    if (!PaletteName(db, name, sizeof(name))) {
        if (db) XFree(db);
        return;
    }
    if (db)
        XFree(db);
    if (strcmp(name, lp_name) == 0)
        return;
    if (lp_hook)
        (*lp_hook)(name);
    if (lp_have_old && NewPixels(name, to)) {
        XErrorHandler old;

        XSync(lp_dpy, False);
        old = XSetErrorHandler(IgnoreErrors);
        lp_ndone = 0;
        RecolorWindows(RootWindow(lp_dpy, lp_screen), lp_old, to, 0);
        UpdateDatabase(lp_old, to);
        if (lp_colors_hook) {
            lp_to = to;
            (*lp_colors_hook)();
            lp_to = NULL;
        }
        XSync(lp_dpy, False);
        XSetErrorHandler(old);
        memcpy(lp_old, to, sizeof(lp_old));
    }
    snprintf(lp_name, sizeof(lp_name), "%s", name);
}

/* For applications that handle root window events themselves (dtwm):
 * pass every event here; palette changes are acted on. */
void
_DtLivePaletteEvent(XEvent *ev)
{
    if (lp_dpy && ev->type == PropertyNotify &&
        ev->xproperty.window == RootWindow(lp_dpy, 0) &&
        ev->xproperty.atom == XA_RESOURCE_MANAGER)
        PaletteChanged();
}

static Boolean
Dispatch(XEvent *ev)
{
    _DtLivePaletteEvent(ev);
    return lp_prev ? (*lp_prev)(ev) : False;
}

/* Called by DtInitialize. */
void
_DtLivePaletteInitialize(Widget w)
{
    XmPixelSet sets[XmCO_NUM_COLORS];
    short      a, i, p, s, t;
    int        use, k;
    Visual    *v;
    XWindowAttributes wa;
    char      *db;

    if (w == NULL || getenv("DT_NO_LIVE_PALETTE"))
        return;
    lp_dpy = XtDisplayOfObject(w);
    lp_screen = XScreenNumberOfScreen(XtScreenOfObject(w));
    v = DefaultVisual(lp_dpy, lp_screen);
    if (v->class == PseudoColor || v->class == GrayScale)
        return;				/* the color server does it */

    if (XmeGetColorObjData(XtScreenOfObject(w), &use, sets,
                           XmCO_NUM_COLORS, &a, &i, &p, &s, &t) &&
        use != XmCO_BLACK_WHITE) {
        for (k = 0; k < NSETS; k++) {
            lp_old[k * 5 + 0] = sets[k].bg;
            lp_old[k * 5 + 1] = sets[k].fg;
            lp_old[k * 5 + 2] = sets[k].ts;
            lp_old[k * 5 + 3] = sets[k].bs;
            lp_old[k * 5 + 4] = sets[k].sc;
        }
        lp_have_old = 1;
    }
    /* Without color object data (the color server itself) the palette
     * is still watched, for the hook. */
    lp_debug = getenv("DT_LIVE_PALETTE_DEBUG") != NULL;
    if (lp_debug && lp_have_old)
        for (k = 0; k < NSETS; k++)
            fprintf(stderr, "livepalette: set %d bg %06lx fg %06lx ts %06lx "
                    "bs %06lx sc %06lx\n", k + 1, sets[k].bg, sets[k].fg,
                    sets[k].ts, sets[k].bs, sets[k].sc);

    /* Clanker: Xlib already fetched RESOURCE_MANAGER when the display
       was opened; don't download it again (Xlib owns this string). */
    db = XResourceManagerString(lp_dpy);
    if (!PaletteName(db, lp_name, sizeof(lp_name)))
        lp_name[0] = '\0';

    /* Our PropertyNotify events on the root window go through Xt. */
    XGetWindowAttributes(lp_dpy, RootWindow(lp_dpy, 0), &wa);
    XSelectInput(lp_dpy, RootWindow(lp_dpy, 0),
                 wa.your_event_mask | PropertyChangeMask);
    lp_prev = XtSetEventDispatcher(lp_dpy, PropertyNotify, Dispatch);
}
