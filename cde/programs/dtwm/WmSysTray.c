/*
 * WmSysTray.c - the system tray, in the Front Panel or as desktop tiles.
 *
 * dtwm is a freedesktop.org system tray (System Tray Protocol 0.3 with
 * XEMBED): it owns the _NET_SYSTEM_TRAY_S<screen> selection,
 * applications ask it to dock their icon windows, and it reparents
 * them into one of two places, chosen by Dtwm*systemTrayMode:
 *
 *   panel (default)  A Front Panel control of TYPE systray holds the
 *                    icons, laid out in rows that fit the panel's
 *                    height.  The control grows to the right as icons
 *                    arrive.
 *
 *   tiles            Each icon gets a tile of its own on the desktop,
 *                    as in GNUstep and Window Maker: a beveled square
 *                    in the window frame colors, stacked in a column
 *                    from a corner of the screen
 *                    (Dtwm*systemTrayTilePosition: topRight, topLeft,
 *                    bottomRight or bottomLeft; Dtwm*systemTrayTileSize
 *                    in pixels).  Tiles are on every workspace and stay
 *                    above application windows (not above menus or the
 *                    lock screen).  Dragging a tile by its edge, or
 *                    anywhere with Alt held, moves it; the place is kept
 *                    per application in ~/.dt/dtwm-traytiles.  The
 *                    Front Panel's tray control is then hidden.
 *
 * Changing the mode takes effect at the next dtwm start or f.restart:
 * dtwm gives the icons back to the root window when it goes away, and
 * the applications dock them again with the new tray.
 *
 * Front Panel controls are gadgets, with no window of their own, so in
 * panel mode the tray is a small window of ours laid over the control,
 * inside the box's window.  Events of our windows, of the icons and of
 * the selection owner are routed to a widget (the box, or for tiles a
 * small unmapped widget of our own) with XtRegisterDrawable and handled
 * by raw event handlers, which leave the widget's own event mask alone.
 *
 * Only core Xlib and Xt (X11R6 XtRegisterDrawable) are used, so this
 * builds wherever dtwm does.  If another program already owns the
 * tray selection, dtwm leaves the tray to it.
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/Intrinsic.h>
#include <X11/StringDefs.h>

#include <Dt/DtXinerama.h>

#include "WmGlobal.h"
#include "WmPanelHide.h"
#include "WmSysTray.h"

extern DtXineramaInfo_t *DtXI;		/* WmMultiHead.c */

#define SYSTEM_TRAY_REQUEST_DOCK    0
#define SYSTEM_TRAY_BEGIN_MESSAGE   1
#define SYSTEM_TRAY_CANCEL_MESSAGE  2

#define XEMBED_EMBEDDED_NOTIFY      0
#define XEMBED_MAPPED               (1 << 0)

#define TRAY_PAD    3       /* panel: space around and between icons */

#define TILE_MIN    24      /* tile size limits (pixels) */
#define TILE_MAX    128
#define TILE_MARGIN(s)  ((s) / 5)   /* tile edge around the icon */

#define PLACE_MAX   64      /* remembered tile places */
#define PLACE_LINE  512

typedef struct {
    Window  win;
    Boolean mapped;         /* the icon's XEMBED_MAPPED flag */
    Window  tile;           /* tiles mode: its tile */
    int     x, y;           /* tiles mode: the tile's position */
    char   *cls, *name;     /* tiles mode: WM_CLASS (or NULL) */
    Boolean placed;         /* tiles mode: put there by the user */
} TrayIcon;

typedef struct {
    char *cls, *name;
    int   x, y;
} TilePlace;

static Widget     tray_w;           /* the Front Panel control (gadget) */
static Widget     tray_parent;      /* gets our windows' events */
static Screen    *tray_screen;
static Window     tray_win;         /* panel: our window over the control */
static Window     tray_owner;       /* owns the selection */
static Atom       a_selection, a_opcode, a_manager, a_xembed,
                  a_xembed_info, a_orientation;
static TrayIcon  *icons;
static int        n_icons, max_icons;
static Dimension  base_width;       /* the control's width when empty */
static Boolean    tray_active;

static Boolean    tiles;            /* tiles mode is running */
static int        tile_size;
static Pixel      tile_bg, tile_top, tile_bottom;
static GC         tile_gc;
static Window     drag_tile = None; /* the tile being dragged */
static int        drag_dx, drag_dy, drag_x0, drag_y0;
static Boolean    drag_moved;
static time_t     raise_sec;        /* keep-on-top rate limit */
static int        raise_count;

static TilePlace  places[PLACE_MAX];
static int        n_places;
static Boolean    places_loaded;


static void TilesReplace (XtPointer, XtIntervalId *);

/* Window of ours that an icon is embedded in. */
#define EMBEDDER(i) (tiles ? icons[i].tile : tray_win)


/* "topRight", "top_right", "TopRight"... all match "topright". */
static Boolean
NameIs (const char *value, const char *want)
{
    if (value == NULL)
        return False;
    for (; *value; value++) {
        if (*value == '_' || *value == '-' || *value == ' ')
            continue;
        if (tolower ((unsigned char) *value) != *want)
            return False;
        want++;
    }
    return *want == '\0';
}

static Boolean
TilesWanted (void)
{
    return NameIs (wmGD.systemTrayMode, "tiles");
}


/*********************************************************************
 *  Panel mode
 *********************************************************************/

/* Lay our window over the control (which may have moved). */
static void
PlaceWindow (void)
{
    Position  x, y;
    Dimension w, h;

    XtVaGetValues (tray_w, XtNx, &x, XtNy, &y,
                   XtNwidth, &w, XtNheight, &h, NULL);
    if (w > 0 && h > 0)
        XMoveResizeWindow (XtDisplay (tray_parent), tray_win, x, y, w, h);
}


/* Icon size: what fits two rows in the panel, 16..24 pixels. */
static int
IconSize (int height)
{
    int size = (height - 3 * TRAY_PAD) / 2;

    if (size > 24) size = 24;
    if (size < 16) size = (height - 2 * TRAY_PAD < 16) ?
                          height - 2 * TRAY_PAD : 16;
    return size > 0 ? size : 1;
}


static void
PanelLayout (void)
{
    Display  *dpy = XtDisplay (tray_parent);
    Dimension width, height;
    int       size, rows, cols, visible, i, k;

    XtVaGetValues (tray_w, XtNheight, &height, NULL);
    size = IconSize (height);
    rows = (height - TRAY_PAD) / (size + TRAY_PAD);
    if (rows < 1) rows = 1;

    for (i = visible = 0; i < n_icons; i++)
        if (icons[i].mapped)
            visible++;
    cols = (visible + rows - 1) / rows;

    /* Center the block of icons vertically. */
    {
        int used = rows * size + (rows - 1) * TRAY_PAD;
        int y0 = ((int) height - used) / 2;
        int x0 = TRAY_PAD;

        for (i = k = 0; i < n_icons; i++) {
            if (!icons[i].mapped) {
                XUnmapWindow (dpy, icons[i].win);
                continue;
            }
            XMoveResizeWindow (dpy, icons[i].win,
                               x0 + (k / rows) * (size + TRAY_PAD),
                               y0 + (k % rows) * (size + TRAY_PAD),
                               size, size);
            XMapRaised (dpy, icons[i].win);
            k++;
        }
    }

    width = cols * (size + TRAY_PAD) + TRAY_PAD;
    if (width < base_width)
        width = base_width;
    XtVaSetValues (tray_w, XtNwidth, width, NULL);
    PlaceWindow ();
}


/*********************************************************************
 *  Tiles mode: remembered places (~/.dt/dtwm-traytiles, lines of
 *  "x<TAB>y<TAB>class<TAB>name", as ~/.dt/dtwm-positions)
 *********************************************************************/

static char *
PlacePath (void)
{
    static char path[1024];
    const char *home = getenv ("HOME");

    if (!home || !*home ||
        snprintf (path, sizeof (path), "%s/.dt/dtwm-traytiles", home) >=
        (int) sizeof (path))
        return NULL;
    return path;
}

/* A WM_CLASS part we can store on one line. */
static Boolean
PlaceUsable (const char *s)
{
    if (!s || !*s || strlen (s) > 200)
        return False;
    for (; *s; s++)
        if (*s == '\t' || *s == '\n' || *s == '\r')
            return False;
    return True;
}

static char *
Dup (const char *s)
{
    char *d = malloc (strlen (s) + 1);

    if (d)
        strcpy (d, s);
    return d;
}

static void
PlacesLoad (void)
{
    char  line[PLACE_LINE], *p, *cls, *name, *end;
    char *path;
    FILE *fp;
    long  x, y;

    places_loaded = True;
    if ((path = PlacePath ()) == NULL || (fp = fopen (path, "r")) == NULL)
        return;
    while (n_places < PLACE_MAX && fgets (line, sizeof (line), fp)) {
        if ((p = strchr (line, '\n')) == NULL)
            break;                  /* overlong or truncated: stop */
        *p = '\0';
        x = strtol (line, &end, 10);
        if (end == line || *end != '\t')
            continue;
        p = end + 1;
        y = strtol (p, &end, 10);
        if (end == p || *end != '\t')
            continue;
        cls = end + 1;
        if ((name = strchr (cls, '\t')) == NULL)
            continue;
        *name++ = '\0';
        if (!PlaceUsable (cls) || !PlaceUsable (name) ||
            x < -32768 || x > 32767 || y < -32768 || y > 32767)
            continue;
        if ((places[n_places].cls = Dup (cls)) == NULL)
            break;
        if ((places[n_places].name = Dup (name)) == NULL) {
            free (places[n_places].cls);
            break;
        }
        places[n_places].x = (int) x;
        places[n_places].y = (int) y;
        n_places++;
    }
    fclose (fp);
}

static void
PlacesSave (void)
{
    char *path = PlacePath ();
    char  tmp[1100];
    FILE *fp;
    int   fd, i;

    if (!path ||
        snprintf (tmp, sizeof (tmp), "%s.XXXXXX", path) >= (int) sizeof (tmp))
        return;
    if ((fd = mkstemp (tmp)) < 0)
        return;
    (void) fchmod (fd, S_IRUSR | S_IWUSR);
    if ((fp = fdopen (fd, "w")) == NULL) {
        close (fd);
        unlink (tmp);
        return;
    }
    for (i = 0; i < n_places; i++)
        fprintf (fp, "%d\t%d\t%s\t%s\n", places[i].x, places[i].y,
                 places[i].cls, places[i].name);
    if (fclose (fp) != 0 || rename (tmp, path) != 0)
        unlink (tmp);
}

static int
PlaceFind (const char *cls, const char *name)
{
    int i;

    for (i = 0; i < n_places; i++)
        if (strcmp (places[i].cls, cls) == 0 &&
            strcmp (places[i].name, name) == 0)
            return i;
    return -1;
}

/* Keep where the user put this icon's tile (most recent first). */
static void
PlaceRemember (TrayIcon *ic)
{
    TilePlace p;
    int       i;

    if (ic->cls == NULL || ic->name == NULL)
        return;
    if ((i = PlaceFind (ic->cls, ic->name)) >= 0) {
        p = places[i];
    } else {
        if (n_places == PLACE_MAX) {
            n_places--;
            free (places[n_places].cls);
            free (places[n_places].name);
        }
        i = n_places++;
        if ((p.cls = Dup (ic->cls)) == NULL ||
            (p.name = Dup (ic->name)) == NULL) {
            free (p.cls);
            n_places--;
            return;
        }
    }
    p.x = ic->x;
    p.y = ic->y;
    memmove (&places[1], &places[0], i * sizeof (TilePlace));
    places[0] = p;
    PlacesSave ();
}


/*********************************************************************
 *  Tiles mode: placement and drawing
 *********************************************************************/

/* Where tiles go: the primary monitor, inside _NET_WORKAREA if another
 * window manager (dtwm -panelonly) publishes one, and clear of the
 * Front Panel when it runs along the top or bottom. */
static void
TileArea (Boolean right, int *ax, int *ay, int *aw, int *ah)
{
    Display       *dpy = DisplayOfScreen (tray_screen);
    unsigned int   w, h, ux, uy;
    Atom           type;
    int            format, px, py, pw, ph;
    unsigned long  n, after;
    unsigned char *data = NULL;

    *ax = 0;
    *ay = 0;
    *aw = WidthOfScreen (tray_screen);
    *ah = HeightOfScreen (tray_screen);

    if (!DtXI)
        DtXI = _DtXineramaInit (dpy);
    if (DtXI && _DtXineramaGetScreen (DtXI, 0, &w, &h, &ux, &uy)) {
        *ax = (int) ux; *ay = (int) uy; *aw = (int) w; *ah = (int) h;
    }

    if (XGetWindowProperty (dpy, RootWindowOfScreen (tray_screen),
                            XInternAtom (dpy, "_NET_WORKAREA", False),
                            0, 4, False, XA_CARDINAL, &type, &format,
                            &n, &after, &data) == Success && data != NULL) {
        if (type == XA_CARDINAL && format == 32 && n >= 4) {
            long *wa = (long *) data;
            int   x0 = *ax > wa[0] ? *ax : (int) wa[0];
            int   y0 = *ay > wa[1] ? *ay : (int) wa[1];
            int   x1 = *ax + *aw < wa[0] + wa[2] ? *ax + *aw
                                                 : (int) (wa[0] + wa[2]);
            int   y1 = *ay + *ah < wa[1] + wa[3] ? *ay + *ah
                                                 : (int) (wa[1] + wa[3]);

            if (x1 - x0 >= tile_size && y1 - y0 >= tile_size) {
                *ax = x0; *ay = y0; *aw = x1 - x0; *ah = y1 - y0;
            }
        }
        XFree (data);
    }

    /* (only where the panel crosses the first column of tiles) */
    if (PanelShownRect (&px, &py, &pw, &ph) &&
        (right ? px + pw > *ax + *aw - tile_size && px < *ax + *aw
               : px < *ax + tile_size && px + pw > *ax) &&
        py < *ay + *ah && py + ph > *ay && ph < *ah / 2) {
        if (py + ph / 2 > *ay + *ah / 2)        /* along the bottom */
            *ah = py - *ay;
        else {                                  /* along the top */
            *ah -= py + ph - *ay;
            *ay = py + ph;
        }
        if (*ah < tile_size)
            *ah = tile_size;
    }
}

static Boolean
TileFree (int self, int x, int y)
{
    int j;

    for (j = 0; j < n_icons; j++)
        if (j != self && icons[j].tile != None &&
            x < icons[j].x + tile_size && icons[j].x < x + tile_size &&
            y < icons[j].y + tile_size && icons[j].y < y + tile_size)
            return False;
    return True;
}

/* The first free slot of the tile column(s) from the chosen corner. */
static void
TileAutoPlace (int i)
{
    int  ax, ay, aw, ah, rows, cols, k, x, y;
    Boolean right = True, bottom = False;
    const char *pos = wmGD.systemTrayTilePosition;

    if (NameIs (pos, "topleft"))
        right = False;
    else if (NameIs (pos, "bottomleft"))
        right = False, bottom = True;
    else if (NameIs (pos, "bottomright"))
        bottom = True;

    TileArea (right, &ax, &ay, &aw, &ah);
    rows = ah / tile_size;
    cols = aw / tile_size;
    if (rows < 1) rows = 1;
    if (cols < 1) cols = 1;

    for (k = 0; k < rows * cols; k++) {
        x = right ? ax + aw - tile_size * (k / rows + 1)
                  : ax + tile_size * (k / rows);
        y = bottom ? ay + ah - tile_size * (k % rows + 1)
                   : ay + tile_size * (k % rows);
        if (TileFree (i, x, y)) {
            icons[i].x = x;
            icons[i].y = y;
            return;
        }
    }
    icons[i].x = right ? ax + aw - tile_size : ax;
    icons[i].y = bottom ? ay + ah - tile_size : ay;
}

/* Keep a tile wholly on the screen. */
static void
TileClamp (int *x, int *y)
{
    int sw = WidthOfScreen (tray_screen), sh = HeightOfScreen (tray_screen);

    if (*x > sw - tile_size) *x = sw - tile_size;
    if (*y > sh - tile_size) *y = sh - tile_size;
    if (*x < 0) *x = 0;
    if (*y < 0) *y = 0;
}

static void
TilePlaceNew (int i)
{
    int k;

    if (!places_loaded)
        PlacesLoad ();
    if (icons[i].cls && icons[i].name &&
        (k = PlaceFind (icons[i].cls, icons[i].name)) >= 0) {
        int x = places[k].x, y = places[k].y;

        TileClamp (&x, &y);
        if (TileFree (i, x, y)) {
            icons[i].x = x;
            icons[i].y = y;
            icons[i].placed = True;
            return;
        }
    }
    TileAutoPlace (i);
}

/* A raised tile around a sunken well that holds the icon. */
static void
TileDraw (Window tile)
{
    Display *dpy = DisplayOfScreen (tray_screen);
    int      s = tile_size, m = TILE_MARGIN (tile_size), k;

    XClearWindow (dpy, tile);
    for (k = 0; k < 2; k++) {
        XSetForeground (dpy, tile_gc, tile_top);
        XDrawLine (dpy, tile, tile_gc, k, k, s - 1 - k, k);
        XDrawLine (dpy, tile, tile_gc, k, k, k, s - 1 - k);
        XSetForeground (dpy, tile_gc, tile_bottom);
        XDrawLine (dpy, tile, tile_gc, k, s - 1 - k, s - 1 - k, s - 1 - k);
        XDrawLine (dpy, tile, tile_gc, s - 1 - k, k, s - 1 - k, s - 1 - k);
    }
    /* the well, one pixel outside the icon */
    XSetForeground (dpy, tile_gc, tile_bottom);
    XDrawLine (dpy, tile, tile_gc, m - 1, m - 1, s - m, m - 1);
    XDrawLine (dpy, tile, tile_gc, m - 1, m - 1, m - 1, s - m);
    XSetForeground (dpy, tile_gc, tile_top);
    XDrawLine (dpy, tile, tile_gc, m - 1, s - m, s - m, s - m);
    XDrawLine (dpy, tile, tile_gc, s - m, m - 1, s - m, s - m);
}

static void
TileGrabAlt (Display *dpy, Window tile)
{
    static unsigned int locks[4] = { 0, LockMask, Mod2Mask,
                                     LockMask | Mod2Mask };
    int k;

    for (k = 0; k < 4; k++)
        XGrabButton (dpy, Button1, Mod1Mask | locks[k], tile, False,
                     ButtonPressMask | ButtonReleaseMask | ButtonMotionMask,
                     GrabModeAsync, GrabModeAsync, None, None);
}

static Window
TileCreate (int i)
{
    Display             *dpy = DisplayOfScreen (tray_screen);
    XSetWindowAttributes a;
    XClassHint           ch;
    Window               tile;
    Atom                 dock;

    a.override_redirect = True;
    a.background_pixel = tile_bg;
    a.border_pixel = tile_bottom;
    a.event_mask = ExposureMask | ButtonPressMask | ButtonReleaseMask |
                   ButtonMotionMask | VisibilityChangeMask;
    tile = XCreateWindow (dpy, RootWindowOfScreen (tray_screen),
                          icons[i].x, icons[i].y, tile_size, tile_size, 0,
                          CopyFromParent, InputOutput, CopyFromParent,
                          CWOverrideRedirect | CWBackPixel | CWBorderPixel |
                          CWEventMask, &a);
    ch.res_name = "trayTile";
    ch.res_class = "DtwmTrayTile";
    XSetClassHint (dpy, tile, &ch);
    dock = XInternAtom (dpy, "_NET_WM_WINDOW_TYPE_DOCK", False);
    XChangeProperty (dpy, tile, XInternAtom (dpy, "_NET_WM_WINDOW_TYPE",
                     False), XA_ATOM, 32, PropModeReplace,
                     (unsigned char *) &dock, 1);
    TileGrabAlt (dpy, tile);
    XtRegisterDrawable (dpy, tile, tray_parent);
    return tile;
}

static void
TilesLayout (void)
{
    Display *dpy = DisplayOfScreen (tray_screen);
    int      m = TILE_MARGIN (tile_size), i;

    for (i = 0; i < n_icons; i++) {
        if (!icons[i].mapped) {
            XUnmapWindow (dpy, icons[i].tile);
            continue;
        }
        XMoveResizeWindow (dpy, icons[i].win, m, m,
                           tile_size - 2 * m, tile_size - 2 * m);
        XMapRaised (dpy, icons[i].win);
        XMapRaised (dpy, icons[i].tile);
    }
}

static int
FindTile (Window w)
{
    int i;

    if (!tiles || w == None)
        return -1;
    for (i = 0; i < n_icons; i++)
        if (icons[i].tile == w)
            return i;
    return -1;
}

/* A tile became covered: raise it again, unless an override-redirect
 * window (a menu, a tooltip, the lock screen, another tile) covers it,
 * and at most 20 times a second, so two keep-on-top programs never
 * fight forever. */
static void
TileKeepOnTop (Window tile)
{
    Display          *dpy = DisplayOfScreen (tray_screen);
    Window            root, parent, *kids = NULL;
    unsigned int      nkids, k;
    XWindowAttributes wa;
    int               i, tx, ty;
    time_t            now = time (NULL);
    Boolean           seen = False;

    if ((i = FindTile (tile)) < 0)
        return;
    tx = icons[i].x;
    ty = icons[i].y;
    if (now != raise_sec) {
        raise_sec = now;
        raise_count = 0;
    }
    if (raise_count >= 20)
        return;

    if (!XQueryTree (dpy, RootWindowOfScreen (tray_screen),
                     &root, &parent, &kids, &nkids))
        return;
    for (k = 0; k < nkids; k++) {
        if (kids[k] == tile) {
            seen = True;
            continue;
        }
        if (!seen)
            continue;               /* below the tile */
        if (XGetWindowAttributes (dpy, kids[k], &wa) &&
            wa.map_state == IsViewable && wa.override_redirect &&
            wa.x < tx + tile_size && tx < wa.x + wa.width +
                                          2 * wa.border_width &&
            wa.y < ty + tile_size && ty < wa.y + wa.height +
                                          2 * wa.border_width) {
            XFree (kids);
            return;
        }
    }
    if (kids)
        XFree (kids);
    raise_count++;
    XRaiseWindow (dpy, tile);
}


/*********************************************************************
 *  Both modes
 *********************************************************************/

static void
Layout (void)
{
    if (tiles)
        TilesLayout ();
    else
        PanelLayout ();
}


static int
FindIcon (Window w)
{
    int i;

    for (i = 0; i < n_icons; i++)
        if (icons[i].win == w)
            return i;
    return -1;
}


/* The XEMBED_MAPPED flag from the icon's _XEMBED_INFO (default on). */
static Boolean
IconWantsMap (Display *dpy, Window w)
{
    Atom           type;
    int            format;
    unsigned long  n, after;
    unsigned char *data = NULL;
    Boolean        mapped = True;

    if (XGetWindowProperty (dpy, w, a_xembed_info, 0, 2, False,
                            a_xembed_info, &type, &format, &n, &after,
                            &data) == Success && data != NULL) {
        if (type == a_xembed_info && format == 32 && n >= 2)
            mapped = (((unsigned long *) data)[1] & XEMBED_MAPPED) != 0;
        XFree (data);
    }
    return mapped;
}


static void
RemoveIcon (int i, Boolean give_back)
{
    Display *dpy = XtDisplay (tray_parent);
    Window   w = icons[i].win;

    XtUnregisterDrawable (dpy, w);
    if (give_back) {
        XSelectInput (dpy, w, NoEventMask);
        XUnmapWindow (dpy, w);
        XReparentWindow (dpy, w, RootWindowOfScreen (tray_screen), 0, 0);
        XRemoveFromSaveSet (dpy, w);
    }
    if (icons[i].tile != None) {
        if (drag_tile == icons[i].tile)
            drag_tile = None;
        XtUnregisterDrawable (dpy, icons[i].tile);
        XDestroyWindow (dpy, icons[i].tile);
    }
    free (icons[i].cls);
    free (icons[i].name);
    memmove (&icons[i], &icons[i + 1],
             (n_icons - i - 1) * sizeof (TrayIcon));
    n_icons--;
}


static void
Dock (Window w)
{
    Display    *dpy = XtDisplay (tray_parent);
    XEvent      ev;
    XClassHint  ch;
    TrayIcon   *ic;

    if (w == None || FindIcon (w) >= 0)
        return;

    if (n_icons == max_icons) {
        int       n = max_icons ? max_icons * 2 : 8;
        TrayIcon *p = (TrayIcon *) realloc (icons, n * sizeof (TrayIcon));

        if (p == NULL)
            return;
        icons = p;
        max_icons = n;
    }

    ic = &icons[n_icons];
    memset (ic, 0, sizeof (TrayIcon));
    ic->win = w;
    ic->tile = None;

    /* The icon window belongs to another client: if it vanishes before
     * we get here, the X errors are ignored by dtwm's error handler. */
    XSelectInput (dpy, w, StructureNotifyMask | PropertyChangeMask);
    XtRegisterDrawable (dpy, w, tray_parent);
    XAddToSaveSet (dpy, w);         /* survive a dtwm restart */

    if (tiles) {
        ch.res_name = ch.res_class = NULL;
        if (XGetClassHint (dpy, w, &ch)) {
            if (PlaceUsable (ch.res_class) && PlaceUsable (ch.res_name)) {
                ic->cls = Dup (ch.res_class);
                ic->name = Dup (ch.res_name);
            }
            if (ch.res_name) XFree (ch.res_name);
            if (ch.res_class) XFree (ch.res_class);
        }
        n_icons++;                  /* TilePlaceNew sees the others */
        TilePlaceNew (n_icons - 1);
        ic->tile = TileCreate (n_icons - 1);
        n_icons--;
    }
    XReparentWindow (dpy, w, EMBEDDER (n_icons), 0, 0);
    ic->mapped = IconWantsMap (dpy, w);
    n_icons++;

    memset (&ev, 0, sizeof (ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.window = w;
    ev.xclient.message_type = a_xembed;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = CurrentTime;
    ev.xclient.data.l[1] = XEMBED_EMBEDDED_NOTIFY;
    ev.xclient.data.l[3] = (long) EMBEDDER (n_icons - 1);
    ev.xclient.data.l[4] = 0;       /* XEMBED protocol version */
    XSendEvent (dpy, w, False, NoEventMask, &ev);

    Layout ();
}


static void
TileButton (XEvent *ev)
{
    Display *dpy = XtDisplay (tray_parent);
    int      i, x, y;

    switch (ev->type) {
    case ButtonPress:
        if (ev->xbutton.button != Button1 ||
            (i = FindTile (ev->xbutton.window)) < 0)
            return;
        drag_tile = icons[i].tile;
        drag_dx = ev->xbutton.x_root - icons[i].x;
        drag_dy = ev->xbutton.y_root - icons[i].y;
        drag_x0 = ev->xbutton.x_root;
        drag_y0 = ev->xbutton.y_root;
        drag_moved = False;
        XRaiseWindow (dpy, drag_tile);
        break;

    case MotionNotify:
        if (drag_tile == None || ev->xmotion.window != drag_tile ||
            (i = FindTile (drag_tile)) < 0)
            return;
        while (XCheckTypedWindowEvent (dpy, drag_tile, MotionNotify, ev))
            ;                       /* only the latest position */
        if (!drag_moved &&
            abs (ev->xmotion.x_root - drag_x0) < wmGD.moveThreshold &&
            abs (ev->xmotion.y_root - drag_y0) < wmGD.moveThreshold)
            return;
        drag_moved = True;
        x = ev->xmotion.x_root - drag_dx;
        y = ev->xmotion.y_root - drag_dy;
        TileClamp (&x, &y);
        icons[i].x = x;
        icons[i].y = y;
        XMoveWindow (dpy, drag_tile, x, y);
        break;

    case ButtonRelease:
        if (ev->xbutton.button != Button1 || drag_tile == None ||
            ev->xbutton.window != drag_tile)
            return;
        if (drag_moved && (i = FindTile (drag_tile)) >= 0) {
            icons[i].placed = True;
            PlaceRemember (&icons[i]);
        }
        drag_tile = None;
        break;
    }
}


static void
TrayEvent (Widget w, XtPointer client_data, XEvent *ev, Boolean *cont)
{
    int i;

    switch (ev->type) {
    case ClientMessage:
        if (ev->xclient.window != tray_owner)
            break;
        if (ev->xclient.message_type == a_opcode &&
            ev->xclient.data.l[1] == SYSTEM_TRAY_REQUEST_DOCK)
            Dock ((Window) ev->xclient.data.l[2]);
        break;

    case DestroyNotify:
        if ((i = FindIcon (ev->xdestroywindow.window)) >= 0) {
            RemoveIcon (i, False);
            Layout ();
        }
        break;

    case ReparentNotify:
        /* Taken away from us (by the application or another tray). */
        if ((i = FindIcon (ev->xreparent.window)) >= 0 &&
            ev->xreparent.parent != EMBEDDER (i)) {
            RemoveIcon (i, False);
            Layout ();
        }
        break;

    case PropertyNotify:
        if (ev->xproperty.atom == a_xembed_info &&
            (i = FindIcon (ev->xproperty.window)) >= 0) {
            icons[i].mapped = IconWantsMap (XtDisplay (tray_parent),
                                            icons[i].win);
            Layout ();
        }
        break;

    case Expose:
        if (ev->xexpose.count == 0 && FindTile (ev->xexpose.window) >= 0)
            TileDraw (ev->xexpose.window);
        break;

    case VisibilityNotify:
        if (ev->xvisibility.state != VisibilityUnobscured)
            TileKeepOnTop (ev->xvisibility.window);
        break;

    case ButtonPress:
    case ButtonRelease:
    case MotionNotify:
        if (tiles)
            TileButton (ev);
        break;

    case SelectionClear:
        /* Another tray took over: hand it our icons. */
        if (ev->xselectionclear.window == tray_owner &&
            ev->xselectionclear.selection == a_selection) {
            tray_active = False;
            while (n_icons > 0)
                RemoveIcon (n_icons - 1, True);
            if (!tiles)
                Layout ();
        }
        break;
    }
}


static void
Start (void)
{
    Display *dpy = XtDisplay (tray_parent);
    Screen  *scr = tray_screen;
    char     name[64];
    long     orientation = tiles ? 1 : 0;   /* VERT for a column */
    XEvent   ev;

    sprintf (name, "_NET_SYSTEM_TRAY_S%d", XScreenNumberOfScreen (scr));
    a_selection   = XInternAtom (dpy, name, False);
    a_opcode      = XInternAtom (dpy, "_NET_SYSTEM_TRAY_OPCODE", False);
    a_manager     = XInternAtom (dpy, "MANAGER", False);
    a_xembed      = XInternAtom (dpy, "_XEMBED", False);
    a_xembed_info = XInternAtom (dpy, "_XEMBED_INFO", False);
    a_orientation = XInternAtom (dpy, "_NET_SYSTEM_TRAY_ORIENTATION", False);

    if (XGetSelectionOwner (dpy, a_selection) != None)
        return;                     /* another tray is running */

    tray_owner = XCreateSimpleWindow (dpy, RootWindowOfScreen (scr),
                                      -1, -1, 1, 1, 0, 0, 0);
    XChangeProperty (dpy, tray_owner, a_orientation, XA_CARDINAL, 32,
                     PropModeReplace, (unsigned char *) &orientation, 1);
    XtRegisterDrawable (dpy, tray_owner, tray_parent);

    XSetSelectionOwner (dpy, a_selection, tray_owner, CurrentTime);
    if (XGetSelectionOwner (dpy, a_selection) != tray_owner)
        return;
    tray_active = True;

    if (!tiles) {
        /* Our window over the control holds the icons; the panel's
         * background shows through it. */
        Position  x, y;
        Dimension w, h;

        XtVaGetValues (tray_w, XtNx, &x, XtNy, &y,
                       XtNwidth, &w, XtNheight, &h, NULL);
        tray_win = XCreateSimpleWindow (dpy, XtWindow (tray_parent),
                                        x, y, w ? w : 1, h ? h : 1, 0, 0, 0);
        XSetWindowBackgroundPixmap (dpy, tray_win, ParentRelative);
        XSelectInput (dpy, tray_win, SubstructureNotifyMask);
        XtRegisterDrawable (dpy, tray_win, tray_parent);
        XMapRaised (dpy, tray_win);
    }
    XtAddRawEventHandler (tray_parent,
                          SubstructureNotifyMask | StructureNotifyMask |
                          PropertyChangeMask |
                          (tiles ? (ExposureMask | VisibilityChangeMask |
                                    ButtonPressMask | ButtonReleaseMask |
                                    PointerMotionMask | ButtonMotionMask)
                                 : 0),
                          True, TrayEvent, NULL);

    /* Tell waiting applications that a tray is here. */
    memset (&ev, 0, sizeof (ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.window = RootWindowOfScreen (scr);
    ev.xclient.message_type = a_manager;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = CurrentTime;
    ev.xclient.data.l[1] = (long) a_selection;
    ev.xclient.data.l[2] = (long) tray_owner;
    XSendEvent (dpy, RootWindowOfScreen (scr), False,
                StructureNotifyMask, &ev);
}


/* Wait until the box is on screen before taking the tray selection.
 * Clanker: a MapNotify on the box starts it right away; the timer is
 * only a fallback and backs off (it used to poll every 500 ms for as
 * long as the panel stayed hidden). */
static Boolean       tray_started = False;
static unsigned long tray_wait = 500;
static Boolean       map_handler = False;

static Boolean
TryStart (void)
{
    XWindowAttributes wa;

    if (tray_started)
        return True;
    if (XtIsRealized (tray_parent) &&
        XGetWindowAttributes (XtDisplay (tray_parent),
                              XtWindow (tray_parent), &wa) &&
        wa.map_state == IsViewable)
    {
        tray_started = True;
        Start ();
        return True;
    }
    return False;
}

static void
MapEH (Widget w, XtPointer client, XEvent *ev, Boolean *cont)
{
    if (ev->type == MapNotify && TryStart ())
    {
        XtRemoveEventHandler (tray_parent, StructureNotifyMask, False,
                              MapEH, NULL);
        map_handler = False;
    }
}

static void
StartWhenShown (XtPointer client_data, XtIntervalId *id)
{
    if (TryStart ())
    {
        if (map_handler)
        {
            XtRemoveEventHandler (tray_parent, StructureNotifyMask, False,
                                  MapEH, NULL);
            map_handler = False;
        }
        return;
    }
    if (!map_handler)
    {
        XtAddEventHandler (tray_parent, StructureNotifyMask, False,
                           MapEH, NULL);
        map_handler = True;
    }
    XtAppAddTimeOut (XtWidgetToApplicationContext (tray_parent), tray_wait,
                     StartWhenShown, NULL);
    tray_wait = (tray_wait * 2 > 8000) ? 8000 : tray_wait * 2;
}


void
SysTrayCreate (Widget control)
{
    if (TilesWanted ()) {
        /* The icons go to desktop tiles: no empty slot in the panel. */
        XtUnmanageChild (control);
        return;
    }
    if (tray_parent != NULL || getenv ("DT_NO_SYSTRAY") != NULL)
        return;                     /* one tray per panel */
    tray_w = control;
    tray_parent = XtIsWidget (control) ? control : XtParent (control);
    tray_screen = XtScreen (tray_parent);
    XtVaGetValues (control, XtNwidth, &base_width, NULL);

    XtAppAddTimeOut (XtWidgetToApplicationContext (tray_parent), 500,
                     StartWhenShown, NULL);
}


void
SysTrayStartTiles (struct _WmScreenData *pSD)
{
    Display *dpy = DISPLAY;

    if (tray_parent != NULL || !TilesWanted () || wmGD.topLevelW == NULL ||
        getenv ("DT_NO_SYSTRAY") != NULL)
        return;
    tiles = True;
    /* A plain, never mapped widget gets the events: the shell's own
     * handlers would take the tiles' structure events for its own. */
    tray_parent = XtVaCreateWidget ("systemTray", coreWidgetClass,
                                    wmGD.topLevelW, XtNwidth, 1,
                                    XtNheight, 1, XtNmappedWhenManaged,
                                    False, NULL);
    XtRealizeWidget (tray_parent);
    tray_screen = ScreenOfDisplay (dpy, pSD->screen);

    tile_size = wmGD.systemTrayTileSize;
    if (tile_size < TILE_MIN) tile_size = TILE_MIN;
    if (tile_size > TILE_MAX) tile_size = TILE_MAX;
    tile_bg = pSD->clientAppearance.background;
    tile_top = pSD->clientAppearance.topShadowColor;
    tile_bottom = pSD->clientAppearance.bottomShadowColor;
    tile_gc = XCreateGC (dpy, RootWindowOfScreen (tray_screen), 0, NULL);

    tray_started = True;
    Start ();
    if (wmGD.useFrontPanel)
        XtAppAddTimeOut (XtWidgetToApplicationContext (tray_parent), 2000,
                         TilesReplace, NULL);
}


/* At startup the icons may dock before the Front Panel is on screen:
 * once it is, put the tiles the user has not placed in their slots
 * again, clear of it. */
static void
TilesReplace (XtPointer client_data, XtIntervalId *id)
{
    Display *dpy = DisplayOfScreen (tray_screen);
    int      i;

    for (i = 0; i < n_icons; i++)
        if (!icons[i].placed)
            icons[i].x = icons[i].y = -10 * tile_size;  /* out of the way */
    for (i = 0; i < n_icons; i++)
        if (!icons[i].placed) {
            TileAutoPlace (i);
            XMoveWindow (dpy, icons[i].tile, icons[i].x, icons[i].y);
        }
}


/* The bounding box of the visible tiles, for edge tiling. */
Boolean
SysTrayTilesRect (int *x, int *y, int *w, int *h)
{
    int i, x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    Boolean any = False;

    if (!tiles || !tray_active)
        return False;
    for (i = 0; i < n_icons; i++) {
        if (!icons[i].mapped)
            continue;
        if (!any || icons[i].x < x0) x0 = icons[i].x;
        if (!any || icons[i].y < y0) y0 = icons[i].y;
        if (!any || icons[i].x + tile_size > x1) x1 = icons[i].x + tile_size;
        if (!any || icons[i].y + tile_size > y1) y1 = icons[i].y + tile_size;
        any = True;
    }
    *x = x0; *y = y0; *w = x1 - x0; *h = y1 - y0;
    return any;
}


/* dtwm is going away: give the icons back to the root window, so the
 * applications live on and dock again with the next tray. */
void
SysTrayShutdown (void)
{
    if (tray_parent == NULL || !tray_active)
        return;
    while (n_icons > 0)
        RemoveIcon (n_icons - 1, True);
    XFlush (XtDisplay (tray_parent));
}
