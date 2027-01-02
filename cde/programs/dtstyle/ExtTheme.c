/*
 * ExtTheme.c - export the current CDE palette to GTK and Qt applications.
 *
 * This file is part of the Clanker Desktop Environment, a fork of the
 * Common Desktop Environment, and is distributed under the same terms
 * (GNU Lesser General Public License, version 2 or later).
 *
 * When "Apply colors to GTK and Qt applications" is enabled in the Color
 * dialog, every palette change regenerates:
 *
 *   ~/.themes/CDE/gtk-2.0/gtkrc          GTK 2 (default engine draws the
 *                                         Motif-style 3D bevels itself)
 *   ~/.themes/CDE/gtk-3.0/gtk.css        GTK 3 (built-in theme + overrides)
 *   ~/.themes/CDE/gtk-4.0/gtk.css        GTK 4 (built-in theme + overrides)
 *   $XDG_CONFIG_HOME/qt5ct/colors/CDE.conf, qt6ct/colors/CDE.conf
 *                                         Qt 5/6 palettes for qt5ct/qt6ct
 *   $XDG_CONFIG_HOME/qt5ct/qss/CDE.qss, qt6ct/qss/CDE.qss
 *                                         etched separators in Qt menus
 *   ~/.dt/theming/qt5ct.conf, qt6ct.conf  qt5ct/qt6ct settings selecting them
 *                                         (and the CDE font size)
 *   ~/.dt/theming/gtk3-settings.ini, gtk4-settings.ini
 *                                         GTK 3/4 font in the CDE font size
 *   ~/.dt/theming/gtk4-user.css          GTK 4 user style sheet (libadwaita)
 *   ~/.dt/theming/xdg/kdeglobals          KDE applications, CDE sessions only
 *   ~/.dt/theming/env                     environment for CDE sessions
 *
 * Nothing global is touched: the theme is selected only through the
 * environment set up by ~/.dt/theming/env, which Xsession.d/0070.dtmodern
 * sources at login, so other desktops on the same account (Plasma, GNOME,
 * ...) keep their own GTK/Qt settings.  dtxsettings puts the qt5ct/qt6ct
 * settings, and the GTK font with the user's other GTK settings, in
 * place of the user's own while CDE sessions run, and the user's back
 * when they end.
 *
 * Only C89 and POSIX.1-2001 interfaces are used, so this builds on every
 * system CDE supports; GTK and Qt are runtime consumers only, never build
 * dependencies.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/param.h>		/* MAXPATHLEN */

#include <X11/Intrinsic.h>
#include <Xm/Xm.h>
#include <Xm/ColorObjP.h>	/* XmeGetColorObjData */

#include "Main.h"
#include "ColorMain.h"
#include "SysCmd.h"
#include "ExtTheme.h"

#define THEME_NAME	"CDE"
#define GEN_MARKER	"dtstyle_generated=true"

typedef struct { int r, g, b; } Rgb;

/*
 * The roles follow Motif's color object (ColorObj.c, UpdateXrm), which
 * colors every Motif application under CDE: windows in the primary
 * color set, dialogs and menus (menu bars included) in the secondary
 * set, text fields, lists and terminals in the text set, and the
 * keyboard focus in the active set.  Lists and text show selections in
 * reversed colors (Motif's default select color).
 */
typedef struct {
    Rgb bg, fg, ts, bs, sc;	/* primary color set: windows, buttons */
    Rgb sec_bg, sec_fg, sec_ts, sec_bs, sec_sc;	/* secondary: dialogs, menus */
    Rgb sec_dis;		/* insensitive text in dialogs and menus */
    Rgb base, text;		/* text color set: text fields, lists */
    Rgb sel_bg, sel_fg;		/* selections: the text set reversed */
    Rgb acc_bg, acc_fg;		/* active color set: focus, accent */
    Rgb dis;			/* insensitive text */
    Rgb mid, midlight;		/* Qt bevel helpers */
    Rgb alt_base, placeholder;
} Scheme;

/* ------------------------------------------------------------------ */
/* colors                                                             */

static Rgb
rgb_of(XColor *c)
{
    Rgb r;
    r.r = c->red >> 8;
    r.g = c->green >> 8;
    r.b = c->blue >> 8;
    return r;
}

static Rgb
mix(Rgb a, Rgb b, int pct_b)
{
    Rgb r;
    r.r = (a.r * (100 - pct_b) + b.r * pct_b) / 100;
    r.g = (a.g * (100 - pct_b) + b.g * pct_b) / 100;
    r.b = (a.b * (100 - pct_b) + b.b * pct_b) / 100;
    return r;
}

/* Rotating set of buffers so a few hex() results can be live at once
 * (emit_template uses one at a time). */
#define HEX_BUFS 32
static const char *
hex(Rgb c)
{
    static char buf[HEX_BUFS][8];
    static int  n = 0;
    char *s = buf[n];
    n = (n + 1) % HEX_BUFS;
    sprintf(s, "#%02x%02x%02x", c.r & 0xff, c.g & 0xff, c.b & 0xff);
    return s;
}

static int
valid_index(palette *p, int i)
{
    return i >= 0 && i < XmCO_MAX_NUM_COLORS && i < p->num_of_colors;
}

/*
 * Which color sets are the windows' (primary), the dialogs' and menus'
 * (secondary), the text fields' (text) and the keyboard focus's
 * (active).  They are the color server's (dtsession's) choice, the
 * same for every palette; a palette picked in the Color dialog's list
 * does not carry them on displays without dynamic colors (every
 * TrueColor one), so ask the color object, as the dialog does for the
 * palette it starts with (AllocatePaletteCells).
 *
 * The answers number the color server's eight sets.  With fewer colors
 * (Settings > Color > Number Of Colors) the palette has only 4 or 2
 * sets, and the server shows palette set colormapping[i] as its set i
 * (dtsession's convert_pixel_set): map them the same way, or the
 * windows would get the active title's colors.
 */
static int
palette_set(int colorUse, int id)
{
    static const int colormapping[4][XmCO_MAX_NUM_COLORS] = {
	{0, 1, 2, 3, 4, 5, 6, 7},	/* XmCO_HIGH_COLOR */
	{0, 1, 2, 3, 1, 1, 2, 1},	/* XmCO_MEDIUM_COLOR */
	{0, 1, 1, 1, 1, 1, 1, 1},	/* XmCO_LOW_COLOR */
	{0, 1, 1, 1, 1, 1, 1, 1}	/* XmCO_BLACK_WHITE */
    };
    int row;

    if (id < 0 || id >= XmCO_MAX_NUM_COLORS)
	return id;
    switch (colorUse) {
    case XmCO_MEDIUM_COLOR: row = 1; break;
    case XmCO_LOW_COLOR:    row = 2; break;
    case XmCO_BLACK_WHITE:  row = 3; break;
    default:                row = 0; break;
    }
    return colormapping[row][id];
}

static void
color_roles(palette *p, int *pri, int *sec, int *txt, int *act)
{
    int        colorUse;
    short      active, inactive, primary, secondary, text;
    XmPixelSet pixels[XmCO_MAX_NUM_COLORS];

    *pri = p->primary;
    *sec = p->secondary;
    *txt = 3;			/* Motif's default textColorSetId, 4 */
    *act = p->active;
    if (style.display != NULL &&
	XmeGetColorObjData(ScreenOfDisplay(style.display, style.screenNum),
			   &colorUse, pixels,
			   XmCO_MAX_NUM_COLORS, &active, &inactive,
			   &primary, &secondary, &text)) {
	*pri = palette_set(colorUse, primary);
	*sec = palette_set(colorUse, secondary);
	*txt = palette_set(colorUse, text);
	*act = palette_set(colorUse, active);
    }
}

static void
make_scheme(palette *p, Scheme *s)
{
    int pri, sec, txt, act;
    ColorSet *P, *S, *T, *A;

    color_roles(p, &pri, &sec, &txt, &act);
    if (!valid_index(p, pri))
	pri = 0;
    if (!valid_index(p, sec))
	sec = pri;
    if (!valid_index(p, txt))
	txt = pri;
    if (!valid_index(p, act))
	act = pri;
    P = &p->color[pri];
    S = &p->color[sec];
    T = &p->color[txt];
    A = &p->color[act];

    s->bg   = rgb_of(&P->bg);
    s->fg   = rgb_of(&P->fg);
    s->ts   = rgb_of(&P->ts);
    s->bs   = rgb_of(&P->bs);
    s->sc   = rgb_of(&P->sc);
    s->sec_bg = rgb_of(&S->bg);
    s->sec_fg = rgb_of(&S->fg);
    s->sec_ts = rgb_of(&S->ts);
    s->sec_bs = rgb_of(&S->bs);
    s->sec_sc = rgb_of(&S->sc);
    s->base = rgb_of(&T->bg);
    s->text = rgb_of(&T->fg);
    s->sel_bg = s->text;
    s->sel_fg = s->base;
    s->acc_bg = rgb_of(&A->bg);
    s->acc_fg = rgb_of(&A->fg);
    s->dis  = mix(s->fg, s->bg, 55);
    s->sec_dis = mix(s->sec_fg, s->sec_bg, 55);
    s->mid  = mix(s->bg, s->bs, 50);
    s->midlight = mix(s->bg, s->ts, 50);
    s->alt_base = mix(s->base, s->bs, 8);
    s->placeholder = mix(s->text, s->base, 50);
}

/* ------------------------------------------------------------------ */
/* files                                                              */

/* mkdir -p, mode 0755 (umask applies). */
static int
make_dirs(const char *path)
{
    char  buf[MAXPATHLEN];
    char *p;

    if (strlen(path) >= sizeof(buf))
	return -1;
    strcpy(buf, path);
    for (p = buf + 1; *p; p++) {
	if (*p == '/') {
	    *p = '\0';
	    if (mkdir(buf, 0755) < 0 && errno != EEXIST)
		return -1;
	    *p = '/';
	}
    }
    if (mkdir(buf, 0755) < 0 && errno != EEXIST)
	return -1;
    return 0;
}

typedef void (*Emitter)(FILE *, Scheme *, const char *);

/* Write dir/name atomically: temp file in the same directory + rename(),
 * so applications never read a half-written theme. */
static int
write_file(const char *dir, const char *name, Emitter emit, Scheme *s,
	   const char *arg)
{
    char  path[MAXPATHLEN], tmp[MAXPATHLEN];
    int   fd;
    FILE *f;
    int   ok;

    if (make_dirs(dir) < 0)
	return -1;
    if (strlen(dir) + strlen(name) + 16 >= sizeof(path))
	return -1;
    sprintf(path, "%s/%s", dir, name);
    sprintf(tmp, "%s/.%s.XXXXXX", dir, name);

    if ((fd = mkstemp(tmp)) < 0)
	return -1;
    if ((f = fdopen(fd, "w")) == NULL) {
	close(fd);
	unlink(tmp);
	return -1;
    }
    (*emit)(f, s, arg);
    ok = !ferror(f);
    if (fclose(f) != 0)
	ok = 0;
    if (ok)
	(void) chmod(tmp, 0644);
    if (!ok || rename(tmp, path) < 0) {
	unlink(tmp);
	return -1;
    }
    return 0;
}

static const char *
home_dir(void)
{
    const char *h = getenv("HOME");
    return (h && *h) ? h : "/";
}

static void
config_home(char *buf, size_t len)
{
    const char *x = getenv("XDG_CONFIG_HOME");
    if (x && *x == '/')
	snprintf(buf, len, "%s", x);
    else
	snprintf(buf, len, "%s/.config", home_dir());
}

/* ------------------------------------------------------------------ */
/* templates                                                          */

/*
 * Templates are arrays of short lines (every literal stays under the
 * 509 characters ISO C90 guarantees, for old vendor compilers) in which
 * "%{name}" is replaced by a scheme color as #rrggbb.
 */
static Rgb *
lookup_color(Scheme *s, const char *name, size_t len)
{
#define C(n, field) if (len == sizeof(n) - 1 && strncmp(name, n, len) == 0) \
			return &s->field
    C("bg", bg); C("fg", fg); C("ts", ts); C("bs", bs); C("sc", sc);
    C("base", base); C("text", text); C("sel_bg", sel_bg);
    C("sel_fg", sel_fg); C("dis", dis); C("mid", mid);
    C("midlight", midlight); C("alt_base", alt_base);
    C("sec_bg", sec_bg); C("sec_fg", sec_fg); C("sec_ts", sec_ts);
    C("sec_bs", sec_bs); C("sec_sc", sec_sc); C("sec_dis", sec_dis);
    C("acc_bg", acc_bg); C("acc_fg", acc_fg);
    C("placeholder", placeholder);
#undef C
    return NULL;
}

static void
emit_template(FILE *f, Scheme *s, const char *const *lines)
{
    const char *p, *end;
    Rgb        *c;

    for (; *lines; lines++) {
	for (p = *lines; *p; p++) {
	    if (p[0] == '%' && p[1] == '{' && s != NULL &&
		strncmp(p + 2, "rgb:", 4) == 0 &&
		(end = strchr(p + 6, '}')) != NULL &&
		(c = lookup_color(s, p + 6, (size_t) (end - p - 6))) != NULL) {
		/* %{rgb:name}: "r,g,b", as KDE color schemes write it */
		fprintf(f, "%d,%d,%d", c->r, c->g, c->b);
		p = end;
	    } else if (p[0] == '%' && p[1] == '{' && s != NULL &&
		(end = strchr(p + 2, '}')) != NULL &&
		(c = lookup_color(s, p + 2, (size_t) (end - p - 2))) != NULL) {
		fputs(hex(*c), f);
		p = end;
	    } else
		putc(*p, f);
	}
	putc('\n', f);
    }
}

static const char *const header_lines[] = {
    "# Generated by dtstyle from the current CDE palette. Do not edit:",
    "# changes are overwritten when the palette changes.",
    "",
    NULL
};

/* ------------------------------------------------------------------ */
/* GTK 2                                                              */

static const char *const gtkrc_lines[] = {
    "gtk-menu-images = 0",
    "gtk-button-images = 0",
    "",
    "style \"cde-default\"",
    "{",
    "    xthickness = 2",
    "    ythickness = 2",
    "    GtkWidget::focus-line-width = 1",
    "    GtkButton::default-border = { 1, 1, 1, 1 }",
    "    GtkScrollbar::min-slider-length = 16",
    "    GtkRange::slider-width = 15",
    "    GtkRange::stepper-size = 15",
    "",
    "    bg[NORMAL]        = \"%{bg}\"",
    "    bg[PRELIGHT]      = \"%{bg}\"",
    "    bg[ACTIVE]        = \"%{sc}\"",
    "    bg[SELECTED]      = \"%{sel_bg}\"",
    "    bg[INSENSITIVE]   = \"%{bg}\"",
    "    fg[NORMAL]        = \"%{fg}\"",
    "    fg[PRELIGHT]      = \"%{fg}\"",
    "    fg[ACTIVE]        = \"%{fg}\"",
    "    fg[SELECTED]      = \"%{sel_fg}\"",
    "    fg[INSENSITIVE]   = \"%{dis}\"",
    "    base[NORMAL]      = \"%{base}\"",
    "    base[PRELIGHT]    = \"%{base}\"",
    "    base[ACTIVE]      = \"%{sel_bg}\"",
    "    base[SELECTED]    = \"%{sel_bg}\"",
    "    base[INSENSITIVE] = \"%{bg}\"",
    "    text[NORMAL]      = \"%{text}\"",
    "    text[PRELIGHT]    = \"%{text}\"",
    "    text[ACTIVE]      = \"%{sel_fg}\"",
    "    text[SELECTED]    = \"%{sel_fg}\"",
    "    text[INSENSITIVE] = \"%{dis}\"",
    "}",
    "",
    "# menu bars and menus in the secondary color set, as in Motif",
    "style \"cde-menu\" = \"cde-default\"",
    "{",
    "    bg[NORMAL]        = \"%{sec_bg}\"",
    "    bg[PRELIGHT]      = \"%{sec_sc}\"",
    "    bg[INSENSITIVE]   = \"%{sec_bg}\"",
    "    fg[NORMAL]        = \"%{sec_fg}\"",
    "    fg[PRELIGHT]      = \"%{sec_fg}\"",
    "    fg[INSENSITIVE]   = \"%{sec_dis}\"",
    "    text[NORMAL]      = \"%{sec_fg}\"",
    "    text[PRELIGHT]    = \"%{sec_fg}\"",
    "}",
    "",
    "class \"GtkWidget\" style \"cde-default\"",
    "widget_class \"*Menu*\" style \"cde-menu\"",
    NULL
};

static void
emit_gtkrc(FILE *f, Scheme *s, const char *unused)
{
    emit_template(f, s, header_lines);
    emit_template(f, s, gtkrc_lines);
}

/* ------------------------------------------------------------------ */
/* GTK 3 / GTK 4                                                      */

/* Raised (outset) and sunken (inset) Motif bevels as CSS borders, one
 * pixel wide as CDE draws them (*enableThinThickness in sys.resources). */
#define RAISED	"border: 1px solid; border-color: @cde_ts @cde_bs @cde_bs @cde_ts;" \
		" border-radius: 0; box-shadow: none;"
#define SUNKEN	"border: 1px solid; border-color: @cde_bs @cde_ts @cde_ts @cde_bs;" \
		" border-radius: 0; box-shadow: none;"
/* The same in the secondary color set (dialogs, menus) */
#define RAISED2	"border: 1px solid; border-color: @cde_sec_ts @cde_sec_bs @cde_sec_bs" \
		" @cde_sec_ts; border-radius: 0; box-shadow: none;"
#define SUNKEN2	"border: 1px solid; border-color: @cde_sec_bs @cde_sec_ts @cde_sec_ts" \
		" @cde_sec_bs; border-radius: 0; box-shadow: none;"

/* GTK's built-in theme gives sane metrics for every widget; the CDE
 * look is layered on top.  GTK 3 calls it Adwaita, GTK 4 "Default". */
static const char *const gtk3_import[] = {
    "@import url(\"resource:///org/gtk/libgtk/theme/Adwaita/gtk-contained.css\");",
    "",
    NULL
};
static const char *const gtk4_import[] = {
    "@import url(\"resource:///org/gtk/libgtk/theme/Default/gtk.css\");",
    "",
    NULL
};

static const char *const gtk_css_lines[] = {
    "@define-color cde_bg %{bg};",
    "@define-color cde_fg %{fg};",
    "@define-color cde_ts %{ts};",
    "@define-color cde_bs %{bs};",
    "@define-color cde_sc %{sc};",
    "@define-color cde_base %{base};",
    "@define-color cde_text %{text};",
    "@define-color cde_sel_bg %{sel_bg};",
    "@define-color cde_sel_fg %{sel_fg};",
    "@define-color cde_dis %{dis};",
    "@define-color cde_sec_bg %{sec_bg};",
    "@define-color cde_sec_fg %{sec_fg};",
    "@define-color cde_sec_ts %{sec_ts};",
    "@define-color cde_sec_bs %{sec_bs};",
    "@define-color cde_sec_sc %{sec_sc};",
    "@define-color cde_sec_dis %{sec_dis};",
    "@define-color cde_acc_bg %{acc_bg};",
    "@define-color cde_acc_fg %{acc_fg};",
    "",
    "/* Named colors that applications and libadwaita look up */",
    "@define-color theme_bg_color @cde_bg;",
    "@define-color theme_fg_color @cde_fg;",
    "@define-color theme_base_color @cde_base;",
    "@define-color theme_text_color @cde_text;",
    "@define-color theme_selected_bg_color @cde_sel_bg;",
    "@define-color theme_selected_fg_color @cde_sel_fg;",
    "@define-color insensitive_bg_color @cde_bg;",
    "@define-color insensitive_fg_color @cde_dis;",
    "@define-color borders @cde_bs;",
    "@define-color window_bg_color @cde_bg;",
    "@define-color window_fg_color @cde_fg;",
    "@define-color view_bg_color @cde_base;",
    "@define-color view_fg_color @cde_text;",
    "@define-color accent_bg_color @cde_acc_bg;",
    "@define-color accent_fg_color @cde_acc_fg;",
    "@define-color accent_color @cde_acc_bg;",
    "@define-color headerbar_bg_color @cde_bg;",
    "@define-color headerbar_fg_color @cde_fg;",
    "@define-color popover_bg_color @cde_sec_bg;",
    "@define-color popover_fg_color @cde_sec_fg;",
    "@define-color dialog_bg_color @cde_sec_bg;",
    "@define-color dialog_fg_color @cde_sec_fg;",
    "@define-color card_bg_color @cde_base;",
    "@define-color card_fg_color @cde_text;",
    "@define-color sidebar_bg_color @cde_bg;",
    "@define-color sidebar_fg_color @cde_fg;",
    "",
    "window, window.background, dialog, .background, menubar, toolbar, .toolbar,",
    "headerbar, .titlebar, actionbar, statusbar, notebook > header, notebook > stack,",
    "stacksidebar, placessidebar, .sidebar, .navigation-sidebar,",
    "menu, .menu, .context-menu, popover, popover > contents {",
    "  background-color: @cde_bg; background-image: none; color: @cde_fg;",
    "  box-shadow: none; text-shadow: none;",
    "}",
    "headerbar, .titlebar { border-bottom: 2px solid @cde_bs; }",
    "separator { background-color: @cde_bs; }",
    "/* Separators in menus and bars: etched like Motif's (bottom-shadow",
    " * line over a top-shadow line), not a flat line */",
    "menu separator, .menu separator, .context-menu separator,",
    "popover.menu separator, popover separator.horizontal,",
    "menubar separator, toolbar separator.horizontal, separator.horizontal {",
    "  background: none; min-height: 0;",
    "  border-top: 1px solid @cde_bs; border-bottom: 1px solid @cde_ts;",
    "}",
    "menu separator, .menu separator, .context-menu separator,",
    "popover.menu separator { margin: 3px 0; }",
    "toolbar separator.vertical, separator.vertical {",
    "  background: none; min-width: 0;",
    "  border-left: 1px solid @cde_bs; border-right: 1px solid @cde_ts;",
    "}",
    "*:disabled { color: @cde_dis; }",
    "",
    "/* Push buttons: raised; pressed = sunken + select color, like Motif */",
    "button {",
    "  background-color: @cde_bg; background-image: none; color: @cde_fg;",
    "  text-shadow: none; -gtk-icon-shadow: none; " RAISED,
    "}",
    "button:hover { background-color: shade(@cde_bg, 1.04); background-image: none; }",
    "button:active, button:checked {",
    "  background-color: @cde_sc; background-image: none; " SUNKEN,
    "}",
    "button:disabled {",
    "  background-color: @cde_bg; background-image: none; color: @cde_dis; " RAISED,
    "}",
    "/* List/tree column headers are push buttons in Motif too */",
    "treeview.view header button, columnview > header > button,",
    "treeview.view header button:hover {",
    "  background-color: @cde_bg; background-image: none; color: @cde_fg; " RAISED,
    "}",
    "button.suggested-action, button.destructive-action {",
    "  background-color: @cde_bg; color: @cde_fg;",
    "}",
    "button.flat { background-color: transparent; border-color: transparent; }",
    "button.flat:hover { background-color: @cde_bg; " RAISED " }",
    "button.flat:active, button.flat:checked { background-color: @cde_sc; " SUNKEN " }",
    "",
    "/* Text fields and views: sunken, primary select color */",
    "entry, spinbutton:not(.vertical), searchbar entry, textview, .view,",
    "treeview.view, iconview, list, listview, columnview, gridview {",
    "  background-color: @cde_base; background-image: none; color: @cde_text;",
    "}",
    "entry, spinbutton:not(.vertical) { " SUNKEN " }",
    "entry:focus, entry:focus-within, spinbutton:focus-within {",
    "  border-color: @cde_bs @cde_ts @cde_ts @cde_bs;",
    "  box-shadow: inset 0 0 0 1px @cde_fg; outline: none;",
    "}",
    "frame > border, scrolledwindow.frame { " SUNKEN " }",
    "",
    "*:selected, .view:selected, treeview.view:selected, row:selected,",
    "iconview:selected, flowboxchild:selected,",
    "selection, entry selection, textview text selection, label selection {",
    "  background-color: @cde_sel_bg; color: @cde_sel_fg;",
    "}",
    "",
    "/* Menus: raised frame; the highlighted item is raised, as in Motif */",
    "menu, .menu, .context-menu, popover.menu, popover.menu > contents {",
    "  padding: 2px; " RAISED,
    "}",
    "menu menuitem, .menu menuitem, menubar > menuitem, popover.menu modelbutton {",
    "  color: @cde_fg; border: 2px solid transparent; border-radius: 0;",
    "}",
    "menu menuitem:hover, .menu menuitem:hover, menubar > menuitem:hover,",
    "popover.menu modelbutton:hover {",
    "  background-color: @cde_bg; color: @cde_fg; " RAISED,
    "}",
    "",
    "/* Scrollbars: select-color trough, raised slider */",
    "scrollbar, scrollbar trough {",
    "  background-color: @cde_sc; background-image: none;",
    "  border: none; border-radius: 0;",
    "}",
    "scrollbar slider {",
    "  min-width: 13px; min-height: 13px; margin: 0;",
    "  background-color: @cde_bg; " RAISED,
    "}",
    "scrollbar slider:hover { background-color: @cde_bg; }",
    "scrollbar slider:active { background-color: @cde_sc; }",
    "",
    "check, radio {",
    "  min-width: 12px; min-height: 12px;",
    "  background-color: @cde_base; background-image: none; color: @cde_text;",
    "  -gtk-icon-shadow: none; " SUNKEN,
    "}",
    "radio { border-radius: 50%; }",
    "check:checked, check:indeterminate, radio:checked,",
    "check:hover, radio:hover, check:checked:hover, radio:checked:hover {",
    "  background-color: @cde_sc; background-image: none; color: @cde_fg;",
    "  border-color: @cde_bs @cde_ts @cde_ts @cde_bs; box-shadow: none;",
    "}",
    "check:not(:checked):not(:indeterminate):hover, radio:not(:checked):hover {",
    "  background-color: @cde_base;",
    "}",
    "",
    "switch { background-color: @cde_sc; background-image: none; " SUNKEN " }",
    "switch:checked { background-color: @cde_sel_bg; }",
    "switch slider { background-color: @cde_bg; background-image: none; " RAISED " }",
    "",
    "progressbar trough, scale trough, levelbar trough {",
    "  background-color: @cde_sc; background-image: none; " SUNKEN,
    "}",
    "progressbar progress, scale highlight, scale trough highlight,",
    "levelbar block.filled {",
    "  background-color: @cde_sel_bg; background-image: none; border: none;",
    "  border-radius: 0; box-shadow: none;",
    "}",
    "scale slider { background-color: @cde_bg; background-image: none; " RAISED " }",
    "",
    "notebook > header > tabs > tab {",
    "  background-color: @cde_sc; color: @cde_fg; " RAISED,
    "}",
    "notebook > header > tabs > tab:checked { background-color: @cde_bg; }",
    "",
    "tooltip, tooltip.background, tooltip > contents {",
    "  background-color: @cde_base; color: @cde_text;",
    "  border: 1px solid @cde_fg; border-radius: 0; box-shadow: none;",
    "}",
    "tooltip * { color: @cde_text; }",
    "",
    "/* Motif's color sets (see Scheme): accents in the active set ... */",
    "switch:checked, progressbar progress, scale highlight,",
    "scale trough highlight, levelbar block.filled {",
    "  background-color: @cde_acc_bg;",
    "}",
    "/* ... dialogs, menu bars and menus in the secondary set ... */",
    "dialog, dialog.background, messagedialog, messagedialog.background,",
    "window.dialog, window.dialog.background, window.dialog > contents,",
    "menubar, menu, .menu, .context-menu, popover, popover > contents,",
    "popover.menu, popover.menu > contents {",
    "  background-color: @cde_sec_bg; background-image: none; color: @cde_sec_fg;",
    "}",
    "menu, .menu, .context-menu, popover.menu, popover.menu > contents {",
    "  padding: 2px; " RAISED2,
    "}",
    "/* the panes of dialogs (a file chooser's places, its action area) */",
    "dialog .background, dialog .sidebar, dialog placessidebar, dialog stacksidebar,",
    "dialog actionbar, dialog toolbar, dialog notebook > header,",
    "dialog notebook > stack, window.dialog .sidebar, window.dialog actionbar,",
    "window.dialog toolbar, window.dialog notebook > header,",
    "window.dialog notebook > stack {",
    "  background-color: @cde_sec_bg; background-image: none; color: @cde_sec_fg;",
    "}",
    "menubar > menuitem, menu menuitem, .menu menuitem, popover.menu modelbutton,",
    "menubar > menuitem label, menu menuitem label, .menu menuitem label,",
    "popover.menu modelbutton label, menu accelerator, popover accelerator {",
    "  color: @cde_sec_fg;",
    "}",
    "dialog *:disabled, messagedialog *:disabled, window.dialog *:disabled,",
    "menu *:disabled, .menu *:disabled, popover *:disabled,",
    "menu menuitem:disabled, popover.menu modelbutton:disabled {",
    "  color: @cde_sec_dis;",
    "}",
    "dialog button, messagedialog button, window.dialog button, popover button,",
    "messagedialog .dialog-action-area button, dialog treeview.view header button,",
    "window.dialog columnview > header > button {",
    "  background-color: @cde_sec_bg; color: @cde_sec_fg; " RAISED2,
    "}",
    "dialog button:hover, messagedialog button:hover, window.dialog button:hover,",
    "popover button:hover {",
    "  background-color: shade(@cde_sec_bg, 1.04);",
    "}",
    "dialog button:active, dialog button:checked, messagedialog button:active,",
    "window.dialog button:active, window.dialog button:checked,",
    "popover button:active, popover button:checked {",
    "  background-color: @cde_sec_sc; " SUNKEN2,
    "}",
    "dialog button.flat, window.dialog button.flat, popover button.flat {",
    "  background-color: transparent; border-color: transparent;",
    "}",
    "dialog separator, window.dialog separator, menubar separator,",
    "menu separator, .menu separator, popover separator.horizontal {",
    "  border-top-color: @cde_sec_bs; border-bottom-color: @cde_sec_ts;",
    "}",
    "/* ... the highlighted menu item etched in, in the select color, as",
    " * CDE's Motif draws it (*enableEtchedInMenu) */",
    "menu menuitem, .menu menuitem, menubar > menuitem, popover.menu modelbutton {",
    "  border: 1px solid transparent; border-radius: 0;",
    "}",
    "menu menuitem:hover, .menu menuitem:hover, menubar > menuitem:hover,",
    "popover.menu modelbutton:hover, popover.menu modelbutton:selected {",
    "  background-color: @cde_sec_sc; background-image: none; color: @cde_sec_fg;",
    "  " SUNKEN2,
    "}",
    "/* Adwaita's white text on selections, unreadable on reversed ones */",
    "label:selected, placessidebar row:selected, placessidebar row:selected label,",
    "row:selected button.flat, row:selected button.sidebar-button,",
    "treeview.view check:selected, treeview.view radio:selected,",
    "modelbutton.flat:selected, .menuitem.button.flat:selected, calendar:selected {",
    "  color: @cde_sel_fg;",
    "}",
    "/* ... and the keyboard focus of text fields in the active set */",
    "entry:focus, entry:focus-within, spinbutton:focus-within {",
    "  box-shadow: inset 0 0 0 1px @cde_acc_bg;",
    "}",
    NULL
};

/* GTK 4 dropped the "border" sub-node of frames. */
static const char *const gtk4_extra_lines[] = {
    "frame { " SUNKEN " }",
    NULL
};

static void
emit_gtk_css(FILE *f, Scheme *s, const char *version)
{
    int gtk4 = (version && version[0] == '4');
    int adw = (version && strcmp(version, "4adw") == 0);

    fputs("/* Generated by dtstyle from the current CDE palette. Do not edit:\n"
	  " * changes are overwritten when the palette changes. */\n\n", f);
    if (adw)
	/* libadwaita applications ignore the theme and load only the user
	 * style sheet, on top of their own: no base theme here.  dtxsettings
	 * puts this in ~/.config/gtk-4.0 during CDE sessions only. */
	fputs("/* dtstyle_generated=true (dtxsettings: CDE sessions only) */\n\n", f);
    else
	emit_template(f, s, gtk4 ? gtk4_import : gtk3_import);
    emit_template(f, s, gtk_css_lines);
    if (gtk4)
	emit_template(f, s, gtk4_extra_lines);
}

static const char *const index_theme_lines[] = {
    "[Desktop Entry]",
    "Type=X-GNOME-Metatheme",
    "Name=" THEME_NAME,
    "Comment=Generated by dtstyle from the current CDE palette",
    "Encoding=UTF-8",
    "",
    "[X-GNOME-Metatheme]",
    "GtkTheme=" THEME_NAME,
    NULL
};

static void
emit_index_theme(FILE *f, Scheme *s, const char *unused)
{
    emit_template(f, s, index_theme_lines);
}

/* ------------------------------------------------------------------ */
/* fonts (Settings > Font)                                            */

/*
 * GTK and Qt applications in the size of the CDE fonts: the pixel size
 * of the chosen system and user fonts, as points at 96 dots per inch,
 * for the generic sans-serif and monospace families.  At a display
 * scale above 1 (dtscale) the CDE fonts are larger by the scale, which
 * GTK and Qt apply themselves (GDK_SCALE and Xft/DPI, QT_SCALE_FACTOR),
 * so it is taken out.  Sizes in half points, 0 when unknown (an Xft
 * font, no display): the applications then keep their own font.
 */
static int sysHalfPts, userHalfPts;

/* DT_SCALE (0065.dtscale) x 100, read without the locale's decimal
 * point; 100 when unset or out of range. */
static int
scale_x100(void)
{
    const char *p = getenv("DT_SCALE");
    int v = 0, frac = 0, digits = 0;

    if (p == NULL || *p < '0' || *p > '9')
	return 100;
    for (; *p >= '0' && *p <= '9'; p++)
	if (v < 100)
	    v = v * 10 + (*p - '0');
    if (*p == '.' || *p == ',')
	for (p++; *p >= '0' && *p <= '9'; p++)
	    if (digits < 2) {
		frac = frac * 10 + (*p - '0');
		digits++;
	    }
    if (digits == 1)
	frac *= 10;
    v = v * 100 + frac;
    return (v < 100 || v > 400) ? 100 : v;
}

/* Pixel size field of an XLFD name, 0 if none. */
static int
xlfd_pixels(const char *name)
{
    int i;

    if (name == NULL || *name != '-')
	return 0;
    for (i = 0; i < 7 && name; i++)
	name = strchr(i ? name + 1 : name, '-');
    return name ? atoi(name + 1) : 0;
}

/*
 * The pixel size of the font a font list resource names: its first
 * font or font set, as the X server resolves it (the Latin-1 font of
 * a -dt-interface font set).
 */
static int
font_pixels(const char *spec)
{
    char         pat[512];
    char       **names;
    size_t       len;
    int          n, i, pick = 0, px = 0;
    XFontStruct *fs;
    Atom         pixelSize;
    unsigned long val;

    if (spec == NULL || style.display == NULL)
	return 0;
    len = strcspn(spec, ":;,=");
    if (len == 0 || len >= sizeof(pat))
	return 0;
    memcpy(pat, spec, len);
    pat[len] = '\0';
    if ((names = XListFonts(style.display, pat, 256, &n)) == NULL)
	return 0;
    for (i = 0; i < n; i++) {
	len = strlen(names[i]);
	if (len > 10 && strcmp(names[i] + len - 10, "-iso8859-1") == 0) {
	    pick = i;
	    break;
	}
    }
    px = xlfd_pixels(names[pick]);
    if (px <= 0 && (fs = XLoadQueryFont(style.display, names[pick]))) {
	pixelSize = XInternAtom(style.display, "PIXEL_SIZE", False);
	if (XGetFontProperty(fs, pixelSize, &val))
	    px = (int) val;
	XFreeFont(style.display, fs);
    }
    XFreeFontNames(names);
    return px > 0 && px < 200 ? px : 0;
}

static int
half_points(const char *spec)
{
    int px = font_pixels(spec), sc = scale_x100(), h;

    if (px <= 0)
	return 0;
    /* px * 72 / 96 / scale, in half points, rounded */
    h = (px * 300 + sc) / (2 * sc);
    return h < 12 ? 12 : h;
}

static void
read_fonts(void)
{
    sysHalfPts = half_points(style.xrdb.systemFontStr);
    userHalfPts = half_points(style.xrdb.userFontStr);
    if (userHalfPts == 0)
	userHalfPts = sysHalfPts;
}

/* "Family<sep>10" or "Family<sep>10.5" */
static void
font_name(char *buf, size_t len, const char *family, char sep, int half)
{
    snprintf(buf, len, "%s%c%d%s", family, sep, half / 2,
	     (half % 2) ? ".5" : "");
}

/*
 * GTK 3/4: settings.ini keys, to ~/.dt/theming; dtxsettings adds the
 * user's own other settings and puts the result in place of the user's
 * settings.ini during CDE sessions (and also gives the font through
 * XSETTINGS, which GTK prefers, when xsettingsd runs).
 */
static void
emit_gtk_ini(FILE *f, Scheme *unused, const char *fontName)
{
    fputs("# Generated by dtstyle: GTK applications in the CDE font size\n"
	  "# (Settings > Font) during CDE sessions; dtxsettings adds the\n"
	  "# user's own other settings.  " GEN_MARKER "\n"
	  "[Settings]\n", f);
    fprintf(f, "gtk-font-name=%s\n", fontName);
}

static void
write_gtk_fonts(void)
{
    char dir[MAXPATHLEN], path[MAXPATHLEN], name[80];
    const char *const files[] = { "gtk3-settings.ini", "gtk4-settings.ini" };
    int i;

    snprintf(dir, sizeof(dir), "%s/.dt/theming", home_dir());
    font_name(name, sizeof(name), "Sans", ' ', sysHalfPts);
    for (i = 0; i < 2; i++) {
	if (sysHalfPts > 0)
	    write_file(dir, files[i], emit_gtk_ini, NULL, name);
	else {
	    snprintf(path, sizeof(path), "%s/%s", dir, files[i]);
	    (void) unlink(path);
	}
    }
}

/* ------------------------------------------------------------------ */
/* Qt 5 / Qt 6 (qt5ct / qt6ct color scheme)                           */

/*
 * QPalette::ColorRole order used by qt5ct/qt6ct:
 * WindowText Button Light Midlight Dark Mid Text BrightText ButtonText
 * Base Window Shadow Highlight HighlightedText Link LinkVisited
 * AlternateBase NoRole ToolTipBase ToolTipText PlaceholderText
 */
static const char *const qt_color_lines[] = {
    "[ColorScheme]",
    "active_colors=%{fg}, %{bg}, %{ts}, %{midlight}, %{bs}, %{mid}, %{text},"
	" #ffffff, %{fg}, %{base}, %{bg}, #000000, %{sel_bg}, %{sel_fg},"
	" #0000ee, #551a8b, %{alt_base}, %{bg}, %{base}, %{text}, %{placeholder}",
    "inactive_colors=%{fg}, %{bg}, %{ts}, %{midlight}, %{bs}, %{mid}, %{text},"
	" #ffffff, %{fg}, %{base}, %{bg}, #000000, %{sel_bg}, %{sel_fg},"
	" #0000ee, #551a8b, %{alt_base}, %{bg}, %{base}, %{text}, %{placeholder}",
    "disabled_colors=%{dis}, %{bg}, %{ts}, %{midlight}, %{bs}, %{mid},"
	" %{placeholder}, #ffffff, %{dis}, %{base}, %{bg}, #000000, %{sel_bg},"
	" %{sel_fg}, #0000ee, #551a8b, %{alt_base}, %{bg}, %{base}, %{text},"
	" %{placeholder}",
    NULL
};

static void
emit_qt_colors(FILE *f, Scheme *s, const char *unused)
{
    emit_template(f, s, qt_color_lines);
}

/*
 * Menu bars and menus in the secondary color set with the highlighted
 * item etched in, and Motif-style etched separators in menus and tool
 * bars, as in GTK.
 */
static const char *const qss_lines[] = {
    "/* Generated by dtstyle from the current CDE palette (Settings > Color). */",
    "QMenuBar { background-color: %{sec_bg}; color: %{sec_fg}; }",
    "QMenuBar::item { background: transparent; padding: 3px 7px;"
	" border: 1px solid transparent; }",
    "QMenuBar::item:selected, QMenuBar::item:pressed {"
	" background-color: %{sec_sc}; color: %{sec_fg};"
	" border-color: %{sec_bs} %{sec_ts} %{sec_ts} %{sec_bs}; }",
    "QMenu { background-color: %{sec_bg}; color: %{sec_fg}; padding: 2px;"
	" border: 1px solid; border-color: %{sec_ts} %{sec_bs} %{sec_bs} %{sec_ts}; }",
    "QMenu::item { padding: 3px 18px 3px 22px; border: 1px solid transparent; }",
    "QMenu::item:selected { background-color: %{sec_sc}; color: %{sec_fg};"
	" border-color: %{sec_bs} %{sec_ts} %{sec_ts} %{sec_bs}; }",
    "QMenu::item:disabled { color: %{sec_dis}; }",
    "QDialog, QMessageBox, QInputDialog, QProgressDialog {"
	" background-color: %{sec_bg}; color: %{sec_fg}; }",
    "QDialog QLabel, QDialog QCheckBox, QDialog QRadioButton, QDialog QGroupBox,"
	" QMessageBox QLabel { color: %{sec_fg}; }",
    "QDialog QLabel:disabled, QDialog QCheckBox:disabled,"
	" QDialog QRadioButton:disabled { color: %{sec_dis}; }",
    "QDialog QPushButton, QMessageBox QPushButton {"
	" background-color: %{sec_bg}; color: %{sec_fg}; padding: 4px 12px;"
	" min-width: 60px; border: 1px solid;"
	" border-color: %{sec_ts} %{sec_bs} %{sec_bs} %{sec_ts}; }",
    "QDialog QPushButton:pressed, QMessageBox QPushButton:pressed,"
	" QDialog QPushButton:checked { background-color: %{sec_sc};"
	" border-color: %{sec_bs} %{sec_ts} %{sec_ts} %{sec_bs}; }",
    "QDialog QPushButton:focus, QMessageBox QPushButton:focus {"
	" outline: 1px solid %{acc_bg}; }",
    "QDialog QPushButton:disabled, QMessageBox QPushButton:disabled {"
	" color: %{sec_dis}; }",
    "QMenu::separator { height: 0px; margin: 3px 0px;"
	" border-top: 1px solid %{sec_bs}; border-bottom: 1px solid %{sec_ts}; }",
    "QToolBar::separator:horizontal { width: 0px; margin: 3px 2px;"
	" border-left: 1px solid %{bs}; border-right: 1px solid %{ts}; }",
    "QToolBar::separator:vertical { height: 0px; margin: 2px 3px;"
	" border-top: 1px solid %{bs}; border-bottom: 1px solid %{ts}; }",
    NULL
};

static void
emit_qss(FILE *f, Scheme *s, const char *unused)
{
    emit_template(f, s, qss_lines);
}

/* arg: "colors path\nstylesheet path" */
static void
emit_qtct_conf(FILE *f, Scheme *s, const char *arg)
{
    const char *nl = strchr(arg, '\n');

    fputs("# Generated by dtstyle: Qt applications in the CDE palette during CDE\n"
	  "# sessions (dtxsettings puts it in place and back).\n"
	  "[Appearance]\ncolor_scheme_path=", f);
    fwrite(arg, 1, nl ? (size_t)(nl - arg) : strlen(arg), f);
    fputs("\ncustom_palette=true\nstyle=Fusion\n\n[Interface]\nstylesheets=", f);
    if (nl)
	fputs(nl + 1, f);
    fputs("\n", f);
    if (sysHalfPts > 0) {
	char name[80];

	font_name(name, sizeof(name), "Sans Serif", ',', sysHalfPts);
	fprintf(f, "\n[Fonts]\ngeneral=\"%s\"\n", name);
	font_name(name, sizeof(name), "Monospace", ',', userHalfPts);
	fprintf(f, "fixed=\"%s\"\n", name);
    }
    fputs("\n[Clanker]\n" GEN_MARKER "\n", f);
}

/*
 * The palette and style sheet go next to qt5ct's/qt6ct's own (under
 * names of their own); the configuration selecting them goes to
 * ~/.dt/theming, from where dtxsettings puts it in place of the user's
 * for CDE sessions only and puts the user's back when they end.
 */
static void
write_qt_conf(const char *tool)
{
    char cfg[MAXPATHLEN], dir[MAXPATHLEN], arg[2 * MAXPATHLEN + 2];
    char name[32];

    config_home(cfg, sizeof(cfg));
    snprintf(arg, sizeof(arg), "%s/%s/colors/" THEME_NAME ".conf\n"
	     "%s/%s/qss/" THEME_NAME ".qss", cfg, tool, cfg, tool);
    snprintf(dir, sizeof(dir), "%s/.dt/theming", home_dir());
    snprintf(name, sizeof(name), "%s.conf", tool);
    write_file(dir, name, emit_qtct_conf, NULL, arg);
}

static void
write_qt(Scheme *s, const char *tool)
{
    char cfg[MAXPATHLEN], dir[MAXPATHLEN];

    config_home(cfg, sizeof(cfg));
    snprintf(dir, sizeof(dir), "%s/%s/colors", cfg, tool);
    write_file(dir, THEME_NAME ".conf", emit_qt_colors, s, NULL);
    snprintf(dir, sizeof(dir), "%s/%s/qss", cfg, tool);
    write_file(dir, THEME_NAME ".qss", emit_qss, s, NULL);
    write_qt_conf(tool);
}

/* ------------------------------------------------------------------ */
/* KDE / Qt with KDE's platform theme (KDE color scheme)              */

/*
 * A "CDE" KDE color scheme in $XDG_DATA_HOME/color-schemes, where KDE
 * looks for them: Plasma's Colors settings (and KDE applications'
 * own color scheme menus) can then offer the CDE palette.  Nothing
 * selects it, so Plasma sessions keep their colors.
 */
#define KDE_SET(group, bg, alt, fg, inact) \
    "[Colors:" group "]", \
    "BackgroundNormal=%{rgb:" bg "}", \
    "BackgroundAlternate=%{rgb:" alt "}", \
    "ForegroundNormal=%{rgb:" fg "}", \
    "ForegroundInactive=%{rgb:" inact "}", \
    "ForegroundActive=%{rgb:acc_bg}", \
    "ForegroundLink=0,0,238", \
    "ForegroundVisited=85,26,139", \
    "ForegroundNegative=191,3,3", \
    "ForegroundNeutral=176,128,0", \
    "ForegroundPositive=0,110,40", \
    "DecorationFocus=%{rgb:acc_bg}", \
    "DecorationHover=%{rgb:bs}", \
    ""

static const char *const kde_color_lines[] = {
    "# Generated by dtstyle from the current CDE palette (Settings > Color).",
    "# Changes are overwritten when the palette changes.",
    "[General]",
    "ColorScheme=CDE",
    "Name=CDE",
    "shadeSortColumn=false",
    "",
    "[KDE]",
    "contrast=7",
    "",
    KDE_SET("Window", "bg", "midlight", "fg", "dis"),
    KDE_SET("View", "base", "alt_base", "text", "placeholder"),
    KDE_SET("Button", "bg", "midlight", "fg", "dis"),
    KDE_SET("Header", "bg", "midlight", "fg", "dis"),
    KDE_SET("Tooltip", "base", "alt_base", "text", "placeholder"),
    KDE_SET("Complementary", "bs", "mid", "ts", "midlight"),
    "[Colors:Selection]",
    "BackgroundNormal=%{rgb:sel_bg}",
    "BackgroundAlternate=%{rgb:sel_bg}",
    "ForegroundNormal=%{rgb:sel_fg}",
    "ForegroundInactive=%{rgb:sel_fg}",
    "ForegroundActive=%{rgb:sel_fg}",
    "ForegroundLink=%{rgb:sel_fg}",
    "ForegroundVisited=%{rgb:sel_fg}",
    "ForegroundNegative=191,3,3",
    "ForegroundNeutral=176,128,0",
    "ForegroundPositive=0,110,40",
    "DecorationFocus=%{rgb:acc_bg}",
    "DecorationHover=%{rgb:acc_bg}",
    "",
    "[WM]",
    "activeBackground=%{rgb:acc_bg}",
    "activeForeground=%{rgb:acc_fg}",
    "activeBlend=%{rgb:acc_bg}",
    "inactiveBackground=%{rgb:bg}",
    "inactiveForeground=%{rgb:fg}",
    "inactiveBlend=%{rgb:bg}",
    NULL
};
#undef KDE_SET

static void
emit_kde_colors(FILE *f, Scheme *s, const char *unused)
{
    emit_template(f, s, kde_color_lines);
}

/*
 * The same colors for KDE applications in CDE sessions: a kdeglobals in
 * ~/.dt/theming/xdg, which 0070.dtmodern puts first in XDG_CONFIG_DIRS
 * for CDE sessions only.  KDE's settings are read from there before the
 * user's own ~/.config/kdeglobals, which wins for everything else; the
 * color groups and the widget style are marked immutable ("[$i]"), so
 * that the colors of another desktop (Breeze Dark, say) and a style
 * that brings its own palette (Kvantum) do not hide the CDE palette.
 * The user's kdeglobals is never written.
 */
static void
emit_kde_session(FILE *f, Scheme *s, const char *unused)
{
    const char *const *l;
    int in_group = 0;

    fputs("# Generated by dtstyle for CDE sessions only (0070.dtmodern adds\n"
	  "# this folder to XDG_CONFIG_DIRS).  Settings > Color: the palette\n"
	  "# for KDE applications; the user's own kdeglobals is left alone.\n", f);
    for (l = kde_color_lines; *l; l++) {
	const char *line[2];

	if (strncmp(*l, "[Colors:", 8) == 0 || strcmp(*l, "[WM]") == 0) {
	    in_group = 1;
	    fprintf(f, "\n%s[$i]\n", *l);
	    continue;
	}
	if ((*l)[0] == '[')
	    in_group = 0;
	if (!in_group || (*l)[0] == '\0')
	    continue;
	line[0] = *l;
	line[1] = NULL;
	emit_template(f, s, line);
    }
    fputs("\n[General]\nColorScheme[$i]=" THEME_NAME "\n"
	  "\n[KDE]\nwidgetStyle[$i]=Fusion\n"
	  "\n[ColorEffects:Inactive][$i]\nEnable=false\n", f);
}

static void
data_home(char *buf, size_t len)
{
    const char *x = getenv("XDG_DATA_HOME");

    if (x && *x == '/')
	snprintf(buf, len, "%s", x);
    else
	snprintf(buf, len, "%s/.local/share", home_dir());
}

static void
write_kde(Scheme *s)
{
    char dir[MAXPATHLEN];

    data_home(dir, sizeof(dir));
    strncat(dir, "/color-schemes", sizeof(dir) - strlen(dir) - 1);
    write_file(dir, THEME_NAME ".colors", emit_kde_colors, s, NULL);

    snprintf(dir, sizeof(dir), "%s/.dt/theming/xdg", home_dir());
    write_file(dir, "kdeglobals", emit_kde_session, s, NULL);
}

/* ------------------------------------------------------------------ */
/* session environment                                                */

/* Plain Bourne/ksh88 syntax: sourced by the ksh Xsession everywhere. */
static const char *const env_lines[] = {
    "# Generated by dtstyle: apply the CDE palette to GTK and Qt applications.",
    "# Sourced at login by Xsession.d/0070.dtmodern.  To turn this off, untick",
    "# \"Apply colors to GTK and Qt applications\" in Settings > Color.",
    "# GTK 3/4 follow the theme live through XSETTINGS (dtxsettings);",
    "# without a settings daemon, GTK_THEME selects it at start.",
    "# A GTK_THEME from elsewhere (/etc/environment, read at login by",
    "# pam_env, or the systemd user environment) would win over both:",
    "# while the settings daemon runs it is emptied (exported empty, so",
    "# programs D-Bus starts get it too; GTK takes empty as unset).",
    "if \"${DT_BINPATH:-/usr/dt/bin}/dtxsettings\" start 2>/dev/null; then",
    "  if [ -n \"$GTK_THEME\" ]; then GTK_THEME=; export GTK_THEME; fi",
    "else",
    "  GTK_THEME=" THEME_NAME "; export GTK_THEME",
    "fi",
    "GTK2_RC_FILES=\"$HOME/.themes/" THEME_NAME "/gtk-2.0/gtkrc\"",
    "GTK_OVERLAY_SCROLLING=0",
    "export GTK2_RC_FILES GTK_OVERLAY_SCROLLING",
    "# Qt (KDE applications too): qt5ct/qt6ct with the CDE palette when",
    "# installed (qt6ct answers to \"qt5ct\" too, so Qt 6 follows as well),",
    "# else Qt's GTK platform theme, which follows the CDE GTK",
    "# theme (live, through XSETTINGS).  A QT_QPA_PLATFORMTHEME set in",
    "# ~/.dtprofile wins.",
    "if [ -z \"$QT_QPA_PLATFORMTHEME\" ]; then",
    "  if type qt5ct >/dev/null 2>&1; then",
    "    QT_QPA_PLATFORMTHEME=qt5ct; export QT_QPA_PLATFORMTHEME",
    "  elif type qt6ct >/dev/null 2>&1; then",
    "    QT_QPA_PLATFORMTHEME=qt6ct; export QT_QPA_PLATFORMTHEME",
    "  else",
    "    QT_QPA_PLATFORMTHEME=gtk3; export QT_QPA_PLATFORMTHEME",
    "  fi",
    "fi",
    NULL
};

static void
emit_env(FILE *f, Scheme *s, const char *unused)
{
    emit_template(f, NULL, env_lines);
}

static void
env_dir(char *buf, size_t len)
{
    snprintf(buf, len, "%s/.dt/theming", home_dir());
}

/* ------------------------------------------------------------------ */
/* public                                                             */

Boolean
ExtThemeEnabled(void)
{
    char dir[MAXPATHLEN], path[MAXPATHLEN];

    env_dir(dir, sizeof(dir));
    snprintf(path, sizeof(path), "%s/env", dir);
    return access(path, F_OK) == 0;
}

static void
generate(palette *p)
{
    Scheme s;
    char   dir[MAXPATHLEN];

    if (p == NULL || p->num_of_colors <= 0)
	return;
    make_scheme(p, &s);
    read_fonts();

    snprintf(dir, sizeof(dir), "%s/.themes/" THEME_NAME, home_dir());
    write_file(dir, "index.theme", emit_index_theme, &s, NULL);
    snprintf(dir, sizeof(dir), "%s/.themes/" THEME_NAME "/gtk-2.0", home_dir());
    write_file(dir, "gtkrc", emit_gtkrc, &s, NULL);
    snprintf(dir, sizeof(dir), "%s/.themes/" THEME_NAME "/gtk-3.0", home_dir());
    write_file(dir, "gtk.css", emit_gtk_css, &s, "3");
    snprintf(dir, sizeof(dir), "%s/.themes/" THEME_NAME "/gtk-4.0", home_dir());
    write_file(dir, "gtk.css", emit_gtk_css, &s, "4");
    snprintf(dir, sizeof(dir), "%s/.dt/theming", home_dir());
    write_file(dir, "gtk4-user.css", emit_gtk_css, &s, "4adw");

    write_qt(&s, "qt5ct");
    write_qt(&s, "qt6ct");
    write_gtk_fonts();
    write_kde(&s);
}

/* The theme files alone (for the Xfce applications, see dtmodernapp),
 * without selecting them for every GTK/Qt application. */
void
ExtThemeGenerate(palette *p)
{
    generate(p);
}

static Boolean
ModernAppsOn(void)
{
    char path[MAXPATHLEN];

    snprintf(path, sizeof(path), "%s/.dt/modern-apps", home_dir());
    return access(path, F_OK) == 0;
}

/* Running GTK applications pick up the new files (dtxsettings). */
void
ExtThemeLive(void)
{
    static char *argv[] = { "dtxsettings", "reload", NULL };

    (void) SysCmdRun(argv, NULL, 10, NULL, NULL);
}

void
ExtThemeApply(palette *p)
{
    if (ExtThemeEnabled() || ModernAppsOn()) {
	generate(p);
	if (ExtThemeEnabled()) {	/* refresh an older env file too */
	    char dir[MAXPATHLEN];

	    env_dir(dir, sizeof(dir));
	    write_file(dir, "env", emit_env, NULL, NULL);
	}
	ExtThemeLive();
    }
}

/*
 * Settings > Font: GTK and Qt applications follow the new size (the
 * palette files stay as they are).
 */
void
ExtThemeFontsChanged(void)
{
    if (!ExtThemeEnabled() && !ModernAppsOn())
	return;
    read_fonts();
    write_qt_conf("qt5ct");
    write_qt_conf("qt6ct");
    write_gtk_fonts();
    ExtThemeLive();
}

void
ExtThemeSetEnabled(Boolean enable, palette *p)
{
    char dir[MAXPATHLEN], path[MAXPATHLEN];

    env_dir(dir, sizeof(dir));
    snprintf(path, sizeof(path), "%s/env", dir);

    if (enable) {
	generate(p);
	write_file(dir, "env", emit_env, NULL, NULL);
	snprintf(path, sizeof(path), "%s/off", dir);
	(void) unlink(path);
    } else {
	FILE *f;

	/* Leave the generated theme files; only stop selecting them.
	 * "off" remembers the choice: without it, 0070.dtmodern turns
	 * the theming on at login, as for a new user. */
	(void) unlink(path);
	/* KDE applications started from now on keep their own colors */
	snprintf(path, sizeof(path), "%s/xdg/kdeglobals", dir);
	(void) unlink(path);
	snprintf(path, sizeof(path), "%s/off", dir);
	if ((f = fopen(path, "w")) != NULL) {
	    fputs("GTK/Qt theming turned off in Settings > Color.\n", f);
	    fclose(f);
	}
    }
    ExtThemeLive();	/* starts or stops xsettingsd as needed */
}

/*
 * For "dtstyle -theme" at login (dtsession): True when the theme is in
 * use and one of its files is missing or older than this dtstyle, as
 * after an upgrade that changed them, so that they are written again
 * without waiting for a palette change.
 */
Boolean
ExtThemeNeeded(void)
{
    static const char *const files[] = {
	"%s/.themes/" THEME_NAME "/gtk-2.0/gtkrc",
	"%s/.themes/" THEME_NAME "/gtk-3.0/gtk.css",
	"%s/.themes/" THEME_NAME "/gtk-4.0/gtk.css",
	"%s/.dt/theming/qt5ct.conf",
	"%s/.dt/theming/qt6ct.conf",
	"%s/.dt/theming/gtk4-user.css",
	"%s/.dt/theming/xdg/kdeglobals",
	NULL
    };
    struct stat self, st;
    char path[MAXPATHLEN];
    int  i, have_self;

    if (!ExtThemeEnabled() && !ModernAppsOn())
	return False;
    have_self = stat(CDE_INSTALLATION_TOP "/bin/dtstyle", &self) == 0;
    for (i = 0; files[i]; i++) {
	snprintf(path, sizeof(path), files[i], home_dir());
	if (stat(path, &st) != 0)
	    return True;
	if (have_self && st.st_mtime < self.st_mtime)
	    return True;
    }
    return False;
}
