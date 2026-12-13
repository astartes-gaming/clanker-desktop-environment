/*
 * SysPanelsMore.c - more Settings pages, in the style of the system
 * settings of other desktops: Search, Displays, Sound, Controllers,
 * Users, Region, Input (keyboard layouts), Removable Media and Window
 * Borders.
 *
 * Included at the end of SysPanels.c (not compiled on its own): the
 * pages use its generic Panel (a status line, a list and buttons).
 * Every page runs the system's own tools (xrandr, pactl/wpctl,
 * setxkbmap, timedatectl, passwd...) without a shell, and shows only
 * what the system can do.
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 */

#include <pwd.h>
#include <grp.h>
#include <dirent.h>
#include <Xm/SelectioB.h>
#include <Xm/FileSB.h>
#include <fcntl.h>
#include "search.h"

/* ------------------------------------------------------------------ */
/* helpers                                                            */
/* ------------------------------------------------------------------ */

/* "[x] label" rows */
static void
CheckRow(Panel *p, Boolean on, const char *label, const char *key)
{
    char buf[400];

    snprintf(buf, sizeof(buf), "[%s] %s", on ? "x" : " ", label);
    PanelAddItem(p, buf, key, "");
}

static void
ValueRow(Panel *p, const char *label, const char *value, const char *key)
{
    char buf[600];

    snprintf(buf, sizeof(buf), "%s: %s", label, value);
    PanelAddItem(p, buf, key, "");
}

static void
Reselect(Panel *p, int row)
{
    if (row >= 0 && row < p->nItems)
        XmListSelectPos(p->list, row + 1, False);
}

/* Run a tool, ignoring its result (the page refreshes afterwards). */
static void
QuietDone(int rc, char *output, XtPointer data)
{
    Panel *p = (Panel *) data;

    if (rc != 0 && p)
        PanelShowFailure(p, MSG(150, "The change could not be made:"), output);
    if (p && p->refresh)
        (*p->refresh)(p);
}

static void
Run(Panel *p, char **argv)
{
    if (!SysCmdRun(argv, NULL, 60, QuietDone, (XtPointer) p) && p)
        ErrDialog(MSG(151, "The program for this is not installed."),
                  style.shell);
}

/* Start a program on its own (a settings tool), not waited for. */
static Boolean
Launch1(const char *prog, const char *arg)
{
    pid_t pid;

    if (!SysCmdHave(prog))
        return False;
    if ((pid = fork()) == 0)
    {
        setsid();
        close(ConnectionNumber(style.display));
        execlp(prog, prog, arg, (char *) NULL);
        _exit(127);
    }
    return pid > 0;
}

/* The first of a NULL-terminated list of programs that is installed. */
static const char *
FirstHave(const char *const *progs)
{
    for (; *progs; progs++)
        if (SysCmdHave(*progs))
            return *progs;
    return NULL;
}

/* ---- choosing from a list (with typing to narrow) ----------------- */

typedef void (*ChooseProc)(const char *choice, XtPointer data);
static ChooseProc chooseProc;
static XtPointer  chooseData;
static Widget     chooseDialog;

static void
ChooseOkCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    XmSelectionBoxCallbackStruct *cb = (XmSelectionBoxCallbackStruct *) call_data;
    char *t = NULL;

    if (cb->value)
        t = (char *) XmStringUnparse(cb->value, NULL, XmCHARSET_TEXT,
                                     XmCHARSET_TEXT, NULL, 0, XmOUTPUT_ALL);
    XtUnmanageChild(w);
    if (t && *t && chooseProc)
        (*chooseProc)(t, chooseData);
    XtFree(t);
}

static void
ChooseCancelCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    XtUnmanageChild(w);
}

static void
Choose(const char *title, const char *prompt, char **items, int n,
       ChooseProc proc, XtPointer data)
{
    XmString *xs, t, pr;
    int       i;

    chooseProc = proc;
    chooseData = data;
    if (!chooseDialog)
    {
        chooseDialog = XmCreateSelectionDialog(style.shell, "chooseDialog",
                                               NULL, 0);
        XtAddCallback(chooseDialog, XmNokCallback, ChooseOkCB, NULL);
        XtAddCallback(chooseDialog, XmNcancelCallback, ChooseCancelCB, NULL);
        XtUnmanageChild(XmSelectionBoxGetChild(chooseDialog,
                                               XmDIALOG_HELP_BUTTON));
        XtUnmanageChild(XmSelectionBoxGetChild(chooseDialog,
                                               XmDIALOG_APPLY_BUTTON));
    }
    xs = (XmString *) XtMalloc((n ? n : 1) * sizeof(XmString));
    for (i = 0; i < n; i++)
        xs[i] = CMPSTR(items[i]);
    t = CMPSTR((char *) prompt);
    pr = CMPSTR("");
    XtVaSetValues(chooseDialog, XmNlistItems, xs, XmNlistItemCount, n,
                  XmNlistLabelString, t, XmNtextString, pr,
                  XmNmustMatch, False, XmNlistVisibleItemCount, 14, NULL);
    XtVaSetValues(XtParent(chooseDialog), XmNtitle, title, NULL);
    for (i = 0; i < n; i++)
        XmStringFree(xs[i]);
    XtFree((char *) xs);
    XmStringFree(t);
    XmStringFree(pr);
    XtManageChild(chooseDialog);
}

/* The lines of a command's output, for Choose(). */
typedef struct {
    char  *title, *prompt;
    ChooseProc proc;
    XtPointer  data;
} ChooseCmd;

static void
ChooseCmdDone(int rc, char *output, XtPointer data)
{
    ChooseCmd *c = (ChooseCmd *) data;
    char     **items = NULL, *line, *text = output;
    int        n = 0;

    while ((line = NextLine(&text)) != NULL)
    {
        while (*line == ' ' || *line == '\t')
            line++;
        if (!*line || strncmp(line, "__RC", 4) == 0)
            continue;
        items = (char **) XtRealloc((char *) items, (n + 1) * sizeof(char *));
        items[n++] = line;
    }
    if (n)
        Choose(c->title, c->prompt, items, n, c->proc, c->data);
    else
        ErrDialog(MSG(152, "Nothing to choose from."), style.shell);
    XtFree((char *) items);
    XtFree((char *) c);
}

static void
ChooseFromCommand(char **argv, char *title, char *prompt, ChooseProc proc,
                  XtPointer data)
{
    ChooseCmd *c = (ChooseCmd *) XtCalloc(1, sizeof(ChooseCmd));

    c->title = title;
    c->prompt = prompt;
    c->proc = proc;
    c->data = data;
    if (!SysCmdRun(argv, NULL, 30, ChooseCmdDone, (XtPointer) c))
    {
        XtFree((char *) c);
        ErrDialog(MSG(151, "The program for this is not installed."),
                  style.shell);
    }
}

/* Show a page, created by 'make' the first time. */
static void
ShowPanel(Panel **pp, Panel *(*make)(Widget))
{
    if (!*pp)
        *pp = (*make)(style.shell);
    if (XtIsManaged((*pp)->dialog))
    {
        if ((*pp)->refresh)
            (*(*pp)->refresh)(*pp);
    }
    else
        XtManageChild((*pp)->dialog);
    XMapRaised(style.display, XtWindow(XtParent((*pp)->dialog)));
}

/* ------------------------------------------------------------------ */
/* Search: what the Front Panel's Search button finds (search.c)       */
/* ------------------------------------------------------------------ */

static Panel *srPanel;

static const struct { const char *name, *url; } engines[] = {
    { "DuckDuckGo", "https://duckduckgo.com/?q=%s" },
    { "Google", "https://www.google.com/search?q=%s" },
    { "Bing", "https://www.bing.com/search?q=%s" },
    { "Startpage", "https://www.startpage.com/do/search?query=%s" },
    { "Brave Search", "https://search.brave.com/search?q=%s" },
    { "Ecosia", "https://www.ecosia.org/search?q=%s" },
    { "Qwant", "https://www.qwant.com/?q=%s" },
    { "Wikipedia", "https://en.wikipedia.org/w/index.php?search=%s" },
};
#define NENGINES ((int) (sizeof(engines) / sizeof(engines[0])))
static const char *fileTools[] = { "auto", "baloo", "plocate", "locate", "find" };
#define NFILETOOLS 5

static Boolean
SrWrite(void)
{
    char  path[1100], tmp[1100];
    FILE *fp;
    SearchConfig *c = &searchConfig;

    snprintf(path, sizeof(path), "%s/.dt/search", style.home);
    snprintf(tmp, sizeof(tmp), "%s.new", path);
    if ((fp = fopen(tmp, "w")) == NULL)
        return False;
    fprintf(fp, "# Settings > Search: what the Front Panel's Search finds\n"
            "apps=%d\nsettings=%d\nwindows=%d\nrecent=%d\nfiles=%d\n"
            "filesEverywhere=%d\ncalc=%d\nweb=%d\nrun=%d\n"
            "maxApps=%d\nmaxFiles=%d\nengine=%s\nengineName=%s\n"
            "fileTool=%s\n",
            c->apps, c->settings, c->windows, c->recent, c->files,
            c->filesEverywhere, c->calc, c->web, c->run, c->maxApps,
            c->maxFiles, c->engine, c->engineName, c->fileTool);
    if (fclose(fp) != 0)
        return False;
    return rename(tmp, path) == 0;
}

static const char *
SrToolLabel(const char *t)
{
    if (strcmp(t, "baloo") == 0) return "Baloo (KDE's file index)";
    if (strcmp(t, "plocate") == 0) return "plocate";
    if (strcmp(t, "locate") == 0) return "locate";
    if (strcmp(t, "find") == 0) return MSG(153, "Look through the home folder");
    return MSG(123, "Automatic");
}

static void
SrRefresh(Panel *p)
{
    SearchConfig *c = &searchConfig;
    char num[16];

    SearchReadConfig();
    PanelClearItems(p);
    CheckRow(p, c->apps, MSG(154, "Applications"), "apps");
    CheckRow(p, c->settings, MSG(155, "Settings pages"), "settings");
    CheckRow(p, c->windows, MSG(156, "Open windows"), "windows");
    CheckRow(p, c->recent, MSG(157, "Recently used files"), "recent");
    CheckRow(p, c->files, MSG(158, "Files and folders, by name"), "files");
    CheckRow(p, c->filesEverywhere,
             MSG(159, "Files outside the home folder too"), "filesEverywhere");
    CheckRow(p, c->calc, MSG(160, "Calculator (type 2*(3+4))"), "calc");
    CheckRow(p, c->web, MSG(161, "Web search"), "web");
    CheckRow(p, c->run, MSG(162, "Run commands"), "run");
    ValueRow(p, MSG(163, "Web search engine"), c->engineName, "engine");
    ValueRow(p, MSG(164, "Find files with"), SrToolLabel(c->fileTool),
             "fileTool");
    snprintf(num, sizeof(num), "%d", c->maxApps);
    ValueRow(p, MSG(165, "Applications shown"), num, "maxApps");
    snprintf(num, sizeof(num), "%d", c->maxFiles);
    ValueRow(p, MSG(166, "Files shown"), num, "maxFiles");
    PanelSetStatus(p, MSG(167,
        "What Search (the Front Panel's magnifier) looks through:"));
}

static void
SrChangeCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p), i;
    const char *k;
    SearchConfig *c = &searchConfig;

    if (row < 0)
        return;
    k = p->keys[row];
#define T(n) if (strcmp(k, #n) == 0) c->n = !c->n; else
    T(apps) T(settings) T(windows) T(recent) T(files) T(filesEverywhere)
    T(calc) T(web) T(run)
#undef T
    if (strcmp(k, "engine") == 0)
    {
        for (i = 0; i < NENGINES; i++)
            if (strcmp(engines[i].name, c->engineName) == 0)
                break;
        i = (i + 1) % NENGINES;
        snprintf(c->engine, sizeof(c->engine), "%s", engines[i].url);
        snprintf(c->engineName, sizeof(c->engineName), "%s", engines[i].name);
    }
    else if (strcmp(k, "fileTool") == 0)
    {
        for (i = 0; i < NFILETOOLS; i++)
            if (strcmp(fileTools[i], c->fileTool) == 0)
                break;
        snprintf(c->fileTool, sizeof(c->fileTool), "%s",
                 fileTools[(i + 1) % NFILETOOLS]);
    }
    else if (strcmp(k, "maxApps") == 0)
        c->maxApps = c->maxApps >= 20 ? 4 : c->maxApps + 4;
    else if (strcmp(k, "maxFiles") == 0)
        c->maxFiles = c->maxFiles >= 30 ? 6 : c->maxFiles + 6;
    if (!SrWrite())
        ErrDialog(MSG(150, "The change could not be made:"), style.shell);
    SrRefresh(p);
    Reselect(p, row);
}

static Panel *
SrMake(Widget shell)
{
    Panel *p = PanelCreate(shell, "searchDialog", MSG(168, "Settings - Search"),
                           NULL);

    p->refresh = SrRefresh;
    XtVaSetValues(p->list, XmNvisibleItemCount, 13, NULL);
    PanelButton(p, MSG(87, "Change"), SrChangeCB);
    XtAddCallback(p->list, XmNdefaultActionCallback, SrChangeCB, (XtPointer) p);
    return p;
}

void
popup_searchBB(Widget shell)
{
    ShowPanel(&srPanel, SrMake);
}

/* ------------------------------------------------------------------ */
/* Displays: the monitors (xrandr; dtdisplays remembers layouts)       */
/* ------------------------------------------------------------------ */

static Panel *dpPanel;

static void
DpListDone(int rc, char *output, XtPointer data)
{
    Panel *p = (Panel *) data;
    char  *line, *text = output, label[400], name[64];
    int    found = 0;

    PanelClearItems(p);
    while ((line = NextLine(&text)) != NULL)
    {
        char geo[64] = "", *s;
        Boolean primary;

        if (line[0] == ' ' || !strstr(line, " connected"))
            continue;
        if (sscanf(line, "%63s", name) != 1)
            continue;
        primary = strstr(line, " primary ") != NULL;
        for (s = strstr(line, " connected") + 10; *s == ' '; s++)
            ;
        if (strncmp(s, "primary ", 8) == 0)
            s += 8;
        if (isdigit((unsigned char) *s))
            sscanf(s, "%63s", geo);
        snprintf(label, sizeof(label), "%s   %s%s", name,
                 geo[0] ? geo : MSG(169, "off"),
                 primary ? MSG(170, "   (primary)") : "");
        PanelAddItem(p, label, name, "");
        found++;
    }
    PanelBusy(p, False);
    PanelSetStatus(p, found ? MSG(171,
        "Connected monitors (Windows+P switches quickly):") :
        MSG(172, "No monitor information (xrandr) is available."));
}

static void
DpRefresh(Panel *p)
{
    char *argv[] = { "xrandr", "--current", NULL };

    PanelBusy(p, True);
    if (!SysCmdRun(argv, NULL, 15, DpListDone, (XtPointer) p))
    {
        PanelBusy(p, False);
        PanelSetStatus(p, MSG(172, "No monitor information (xrandr) is available."));
    }
}

static void
DpMode(Panel *p, const char *mode)
{
    char *argv[] = { CDE_INSTALLATION_TOP "/bin/dtdisplays", (char *) mode, NULL };

    Run(p, argv);
}

static void DpExtendCB(Widget w, XtPointer c, XtPointer d) { DpMode((Panel *) c, "extend"); }
static void DpMirrorCB(Widget w, XtPointer c, XtPointer d) { DpMode((Panel *) c, "mirror"); }

static void
DpPrimaryCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p);
    char  *argv[] = { "sh", "-c",
        "xrandr --output \"$1\" --primary && \"$2\" save", "sh", NULL,
        CDE_INSTALLATION_TOP "/bin/dtdisplays", NULL };

    if (row < 0)
        return;
    argv[4] = p->keys[row];
    Run(p, argv);
}

static void
DpOnlyCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p), i, n = 0;
    char  *argv[64];

    if (row < 0)
        return;
    argv[n++] = "xrandr";
    argv[n++] = "--output"; argv[n++] = p->keys[row];
    argv[n++] = "--auto"; argv[n++] = "--primary";
    for (i = 0; i < p->nItems && n < 60; i++)
        if (i != row)
        {
            argv[n++] = "--output"; argv[n++] = p->keys[i];
            argv[n++] = "--off";
        }
    argv[n] = NULL;
    Run(p, argv);
}

static void
DpArrangeCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    if (!Launch1(CDE_INSTALLATION_TOP "/bin/dtdisplays", NULL))
        Launch1("dtdisplays", NULL);
}

/* ---- night light (dtnightlight; ~/.dt/nightlight) ---------------- */

static int
NlGet(const char *key, int def)
{
    char  path[1100], line[128];
    FILE *fp;
    size_t n = strlen(key);
    int   v = def;

    snprintf(path, sizeof(path), "%s/.dt/nightlight", style.home);
    if ((fp = fopen(path, "r")) == NULL)
        return def;
    while (fgets(line, sizeof(line), fp))
        if (strncmp(line, key, n) == 0 && line[n] == '=')
            v = atoi(line + n + 1);
    fclose(fp);
    return v;
}

static void
NlSet(int on, int from, int to, int temp)
{
    char  path[1100], tmp[1100];
    FILE *fp;
    char *argv[] = { CDE_INSTALLATION_TOP "/bin/dtnightlight", "restart", NULL };

    snprintf(path, sizeof(path), "%s/.dt/nightlight", style.home);
    snprintf(tmp, sizeof(tmp), "%s.new", path);
    if ((fp = fopen(tmp, "w")) == NULL)
        return;
    fprintf(fp, "# Settings > Displays > Night light (dtnightlight)\n"
            "on=%d\nfrom=%d\nto=%d\ntemp=%d\n", on, from, to, temp);
    if (fclose(fp) == 0 && rename(tmp, path) == 0)
        (void) SysCmdRun(argv, NULL, 20, NULL, NULL);
}

static void
NlToggleCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    XmToggleButtonCallbackStruct *cb = (XmToggleButtonCallbackStruct *) call_data;

    NlSet(cb->set ? 1 : 0, NlGet("from", 20), NlGet("to", 7),
          NlGet("temp", 4000));
}

static const char *nlHours[] = { "20:00 - 07:00", "21:00 - 06:00",
                                 "19:00 - 07:00", "22:00 - 07:00",
                                 "18:00 - 08:00", "00:00 - 24:00 (always)" };

static void
NlHoursChosen(const char *choice, XtPointer data)
{
    int from = 20, to = 7;

    if (sscanf(choice, "%d:00 - %d", &from, &to) != 2 || from < 0 ||
        from > 23 || to < 0 || to > 24)
        return;
    if (from == 0 && to == 24)
        to = 24;
    NlSet(1, from, to, NlGet("temp", 4000));
    XmToggleButtonGadgetSetState(((Panel *) data)->toggle, True, False);
}

static void
NlHoursCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Choose(MSG(277, "Night Light Hours"), MSG(278, "When the colors are warmer:"),
           (char **) nlHours, 6, NlHoursChosen, client_data);
}

static const char *nlWarmth[] = { "3000 K  (warmest)", "3500 K", "4000 K",
                                  "4500 K", "5000 K  (slight)" };

static void
NlWarmthChosen(const char *choice, XtPointer data)
{
    int t = atoi(choice);

    if (t < 3000 || t > 6500)
        return;
    NlSet(1, NlGet("from", 20), NlGet("to", 7), t);
    XmToggleButtonGadgetSetState(((Panel *) data)->toggle, True, False);
}

static void
NlWarmthCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Choose(MSG(279, "Night Light Warmth"), MSG(280, "How warm the colors get:"),
           (char **) nlWarmth, 5, NlWarmthChosen, client_data);
}

/* Scale (HiDPI): ~/.dt/scale, applied by dtscale -- CDE's fonts and
 * resources at once for windows opened afterwards, GTK, Qt and the icon
 * sizes at the next login (Xsession.d/0065.dtscale). */
static char *scaleItems[] = {
    "Automatic", "1x (100%)", "1.25x (125%)", "1.5x (150%)",
    "2x (200%)", "2.5x (250%)", "3x (300%)"
};
static char *scaleValues[] = { "auto", "1", "1.25", "1.5", "2", "2.5", "3" };
static char scaleAuto[80];

static void
ScaleChosen(const char *choice, XtPointer data)
{
    Panel *p = (Panel *) data;
    char  path[1100];
    FILE *fp;
    int   i;
    char *argv[] = { CDE_INSTALLATION_TOP "/bin/dtscale", NULL };

    for (i = 0; i < (int) XtNumber(scaleItems); i++)
        if (strcmp(choice, i == 0 ? scaleAuto : scaleItems[i]) == 0)
            break;
    if (i == (int) XtNumber(scaleItems))
        return;
    snprintf(path, sizeof(path), "%s/.dt/scale", style.home);
    if ((fp = fopen(path, "w")) == NULL)
    {
        ErrDialog(MSG(134, "The setting could not be changed."), style.shell);
        return;
    }
    fprintf(fp, "%s\n", scaleValues[i]);
    fclose(fp);
    Run(p, argv);
    InfoDialog(MSG(301, "The new size applies to windows opened from now on;\n"
                        "log out and back in for the whole desktop\n"
                        "(icons, the Front Panel, GTK and Qt programs)."),
               style.shell, False);
}

static void
ScaleCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    FILE *pp;
    char  now[16] = "1";
    char *items[XtNumber(scaleItems)];
    int   i;

    /* what Automatic would give on this monitor */
    if ((pp = popen(CDE_INSTALLATION_TOP "/bin/dtscale -auto", "r")) != NULL)
    {
        if (fgets(now, sizeof(now), pp))
            now[strcspn(now, "\n")] = '\0';
        pclose(pp);
    }
    snprintf(scaleAuto, sizeof(scaleAuto), "%s (%sx %s)",
             MSG(302, "Automatic"), now, MSG(303, "on this monitor"));
    items[0] = scaleAuto;
    for (i = 1; i < (int) XtNumber(scaleItems); i++)
        items[i] = scaleItems[i];
    Choose(MSG(304, "Scale"),
           MSG(305, "Size of text, icons and controls (for high-resolution screens):"),
           items, XtNumber(scaleItems), ScaleChosen, client_data);
}

/* Saved logins: where Chromium and Electron programs (browsers,
 * Claude, VS Code, Discord...) keep them, ~/.dt/password-store, used
 * by Xsession.d/0070.dtmodern at login.  They pick KWallet or GNOME
 * Keyring from the desktop's name, so in a CDE session they would use
 * neither (a fixed-key file another desktop cannot read: signed out
 * on every change of desktop) unless told which one. */
#define PW_N 3
static const char *pwValues[PW_N] = { "", "kwallet", "gnome" };
static char pwItem[PW_N][160];

static const char *
PasswordsName(int i)
{
    switch (i)
    {
    case 1:  return MSG(313, "KWallet (as Plasma)");
    case 2:  return MSG(314, "GNOME Keyring (as GNOME, Xfce, Cinnamon)");
    default: return MSG(310, "Automatic");
    }
}

/* What Automatic gives here, as 0070.dtmodern decides. */
static int
PasswordsAuto(void)
{
    if (SysCmdHave("kwalletd6") || SysCmdHave("kwalletd5"))
        return 1;
    if (SysCmdHave("gnome-keyring-daemon"))
        return 2;
    return 0;
}

static int
PasswordsRead(void)
{
    char  path[1100], line[40];
    FILE *fp;
    int   i, r = 0;

    snprintf(path, sizeof(path), "%s/.dt/password-store", style.home);
    if ((fp = fopen(path, "r")) == NULL)
        return 0;
    if (fgets(line, sizeof(line), fp))
    {
        line[strcspn(line, "\r\n")] = '\0';
        for (i = 1; i < PW_N; i++)
            if (strcmp(line, pwValues[i]) == 0)
                r = i;
    }
    fclose(fp);
    return r;
}

static const char *
PasswordsLabel(void)
{
    static char buf[200];
    int c = PasswordsRead(), a;

    if (c)
        return PasswordsName(c);
    a = PasswordsAuto();
    snprintf(buf, sizeof(buf), "%s: %s", PasswordsName(0),
             a ? PasswordsName(a) : MSG(309, "none installed"));
    return buf;
}

static void
PasswordsChosen(const char *choice, XtPointer data)
{
    char  path[1100];
    FILE *fp;
    int   i;

    for (i = 0; i < PW_N; i++)
        if (strcmp(choice, pwItem[i]) == 0)
            break;
    if (i == PW_N || i == PasswordsRead())
        return;
    snprintf(path, sizeof(path), "%s/.dt/password-store", style.home);
    if (i == 0)
        unlink(path);
    else if ((fp = fopen(path, "w")) == NULL || fprintf(fp, "%s\n",
             pwValues[i]) < 0 || fclose(fp) != 0)
    {
        ErrDialog(MSG(134, "The setting could not be changed."), style.shell);
        return;
    }
    if (sesPanel)
        SesRefresh(sesPanel);
    InfoDialog(MSG(308, "Log out and back in for this to apply.\n"
                        "Programs keep the logins saved in the one chosen:\n"
                        "choose the one your other desktop uses."),
               style.shell, False);
}

static void
PasswordsChoose(void)
{
    char *items[PW_N];
    int   i;

    for (i = 0; i < PW_N; i++)
    {
        if (i == 0)
            snprintf(pwItem[i], sizeof(pwItem[i]), "%s: %s",
                     PasswordsName(0), PasswordsAuto() ?
                     PasswordsName(PasswordsAuto()) :
                     MSG(309, "none installed"));
        else
            snprintf(pwItem[i], sizeof(pwItem[i]), "%s", PasswordsName(i));
        items[i] = pwItem[i];
    }
    Choose(MSG(312, "Saved logins"),
           MSG(315, "Where browsers and Electron programs keep saved logins:"),
           items, PW_N, PasswordsChosen, NULL);
}

/* Name and logo: CLDE's (the C(L)DE logo) or the original CDE ones.
 * Yours is ~/.dt/branding (the startup screen); the system's,
 * CDE_CONFIGURATION_TOP/config/branding, also sets dtlogin's logo and
 * the session's name in login screens.  dtbranding writes that one,
 * run through pkexec. */
#define BR_N 2
static const char *brValues[BR_N] = { "clde", "cde" };
static char brItem[BR_N][160];
static int  brPending = -1;	/* choice being applied system-wide */

#ifndef CDE_INSTALLATION_TOP
#define CDE_INSTALLATION_TOP "/usr/dt"
#endif
#ifndef CDE_CONFIGURATION_TOP
#define CDE_CONFIGURATION_TOP "/etc/dt"
#endif

static const char *
BrandingName(int i)
{
    return i == 1 ? MSG(317, "Classic CDE (Common Desktop Environment, "
                             "the original logo)")
                  : MSG(316, "CLDE (Clanker Desktop Environment, "
                             "the C(L)DE logo)");
}

/* 0 clde, 1 cde, -1 no (valid) file. */
static int
BrandingFile(const char *path)
{
    char  line[40];
    FILE *fp;
    int   i, r = -1;

    if ((fp = fopen(path, "r")) == NULL)
        return -1;
    if (fgets(line, sizeof(line), fp))
    {
        line[strcspn(line, " \t\r\n")] = '\0';
        for (i = 0; i < BR_N; i++)
            if (strcmp(line, brValues[i]) == 0)
                r = i;
    }
    fclose(fp);
    return r;
}

static int
BrandingRead(void)
{
    char path[1100];
    int  r;

    snprintf(path, sizeof(path), "%s/.dt/branding", style.home);
    if ((r = BrandingFile(path)) < 0)
        r = BrandingFile(CDE_CONFIGURATION_TOP "/config/branding");
    return r < 0 ? 0 : r;
}

static const char *
BrandingLabel(void)
{
    return BrandingRead() == 1 ? MSG(318, "Classic CDE") : "CLDE";
}

static void
BrandingSystemDone(int rc, char *output, XtPointer data)
{
    int i = brPending;

    brPending = -1;
    if (rc == 0)
    {
        InfoDialog(MSG(319, "Used from your next login, and by the login "
                            "screen."), style.shell, False);
        return;
    }
    /* Cancelled or refused: say how to do it by hand. */
    {
        char msg[600];

        snprintf(msg, sizeof(msg), "%s\n\n    sudo %s/bin/dtbranding "
                 "--system %s",
                 MSG(320, "Used from your next login.  The login screen "
                          "keeps its look; to change it as well, run:"),
                 CDE_INSTALLATION_TOP, brValues[i < 0 ? 0 : i]);
        InfoDialog(msg, style.shell, False);
    }
}

static void
BrandingChosen(const char *choice, XtPointer data)
{
    char  path[1100];
    FILE *fp;
    int   i, sys;

    for (i = 0; i < BR_N; i++)
        if (strcmp(choice, brItem[i]) == 0)
            break;
    if (i == BR_N || brPending >= 0)
        return;
    snprintf(path, sizeof(path), "%s/.dt", style.home);
    (void) mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/.dt/branding", style.home);
    if ((fp = fopen(path, "w")) == NULL ||
        fprintf(fp, "%s\n", brValues[i]) < 0 || fclose(fp) != 0)
    {
        ErrDialog(MSG(134, "The setting could not be changed."), style.shell);
        return;
    }
    if (sesPanel)
        SesRefresh(sesPanel);

    /* The login screen follows the system's choice (none: CLDE);
     * change it as root when it differs. */
    sys = BrandingFile(CDE_CONFIGURATION_TOP "/config/branding");
    if ((sys < 0 ? 0 : sys) == i)
    {
        InfoDialog(MSG(319, "Used from your next login, and by the login "
                            "screen."), style.shell, False);
        return;
    }
    brPending = i;
    if (SysCmdHave("pkexec"))
    {
        char *argv[5];

        argv[0] = "pkexec";
        argv[1] = CDE_INSTALLATION_TOP "/bin/dtbranding";
        argv[2] = "--system";
        argv[3] = (char *) brValues[i];
        argv[4] = NULL;
        if (SysCmdRun(argv, NULL, 300, BrandingSystemDone, NULL))
            return;
    }
    BrandingSystemDone(1, NULL, NULL);
}

static void
BrandingChoose(void)
{
    char *items[BR_N];
    int   i;

    for (i = 0; i < BR_N; i++)
    {
        snprintf(brItem[i], sizeof(brItem[i]), "%s", BrandingName(i));
        items[i] = brItem[i];
    }
    Choose(MSG(321, "Name and logo"),
           MSG(322, "The desktop's name and logo at login and startup:"),
           items, BR_N, BrandingChosen, NULL);
}

/* ---- Session > Login and lock screen picture ---------------------- */

/* The logo, or a square analog clock like the Front Panel's
 * (<Dt/ClockFaceP.h>), on the lock screen (~/.dt/login-picture) and the
 * login screen (the system's, changed as root by dtbranding
 * --system-picture). */
static const char *const picValues[] = { "logo", "clock" };
static char picItem[2][120];
static int  picPending = -1;

/* 0 logo, 1 clock, -1 no (valid) file */
static int
PictureFile(const char *path)
{
    char  word[16];
    FILE *fp = fopen(path, "r");
    int   r = -1;

    if (!fp)
        return -1;
    if (fscanf(fp, "%15s", word) == 1)
        r = strcmp(word, "clock") == 0 ? 1 : strcmp(word, "logo") == 0 ? 0
                                                                     : -1;
    fclose(fp);
    return r;
}

static int
PictureRead(void)
{
    char path[1100];
    int  r;

    snprintf(path, sizeof(path), "%s/.dt/login-picture", style.home);
    if ((r = PictureFile(path)) < 0)
        r = PictureFile(CDE_CONFIGURATION_TOP "/config/login-picture");
    return r < 0 ? 0 : r;
}

static const char *
PictureName(int i)
{
    return i == 1 ? MSG(341, "a clock") : MSG(342, "the logo");
}

static const char *
PictureLabel(void)
{
    return PictureName(PictureRead());
}

static void
PictureSystemDone(int rc, char *output, XtPointer data)
{
    int i = picPending < 0 ? 0 : picPending;

    picPending = -1;
    if (rc == 0)
    {
        InfoDialog(MSG(343, "Shown on the lock screen, and on the login "
                            "screen."), style.shell, False);
        return;
    }
    {
        char msg[600];

        snprintf(msg, sizeof(msg), "%s\n\n    sudo %s/bin/dtbranding "
                 "--system-picture %s",
                 MSG(344, "Shown on the lock screen.  The login screen "
                          "keeps its picture; to change it as well, run:"),
                 CDE_INSTALLATION_TOP, picValues[i]);
        InfoDialog(msg, style.shell, False);
    }
}

static void
PictureChosen(const char *choice, XtPointer data)
{
    char  path[1100];
    FILE *fp;
    int   i, sys;

    for (i = 0; i < 2; i++)
        if (strcmp(choice, picItem[i]) == 0)
            break;
    if (i == 2 || picPending >= 0)
        return;
    snprintf(path, sizeof(path), "%s/.dt", style.home);
    (void) mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/.dt/login-picture", style.home);
    if ((fp = fopen(path, "w")) == NULL ||
        fprintf(fp, "%s\n", picValues[i]) < 0 || fclose(fp) != 0)
    {
        ErrDialog(MSG(134, "The setting could not be changed."), style.shell);
        return;
    }
    if (sesPanel)
        SesRefresh(sesPanel);

    /* the login screen: the system's choice, changed as root */
    sys = PictureFile(CDE_CONFIGURATION_TOP "/config/login-picture");
    if ((sys < 0 ? 0 : sys) == i)
    {
        InfoDialog(MSG(343, "Shown on the lock screen, and on the login "
                            "screen."), style.shell, False);
        return;
    }
    picPending = i;
    if (SysCmdHave("pkexec"))
    {
        char *argv[5];

        argv[0] = "pkexec";
        argv[1] = CDE_INSTALLATION_TOP "/bin/dtbranding";
        argv[2] = "--system-picture";
        argv[3] = (char *) picValues[i];
        argv[4] = NULL;
        if (SysCmdRun(argv, NULL, 300, PictureSystemDone, NULL))
            return;
    }
    PictureSystemDone(1, NULL, NULL);
}

static void
PictureChoose(void)
{
    char *items[2];
    int   i;

    for (i = 0; i < 2; i++)
    {
        snprintf(picItem[i], sizeof(picItem[i]), "%s",
                 i == 1 ? MSG(345, "A square analog clock")
                        : MSG(346, "The logo"));
        items[i] = picItem[i];
    }
    Choose(MSG(340, "Login and lock screen picture"),
           MSG(347, "The picture beside the password on the login and "
                    "lock screens:"),
           items, 2, PictureChosen, NULL);
}

/* ---- Session > Startup logo --------------------------------------- */

/* The startup screen's logo: the desktop's (Name and logo), or an image
 * of the user's own, copied to ~/.dt/startup-logo.<png|xpm|jpg> so that
 * it stays when the original moves.  dthello shows it. */
#define LOGO_MAX_BYTES	(8 * 1024 * 1024)
#define LOGO_MAX_SIDE	256
static const char *const logoExts[] = { "png", "xpm", "jpg", NULL };
static Widget logoFsb = NULL;

static Boolean
LogoPath(char *buf, size_t len)
{
    struct stat st;
    int i;

    for (i = 0; logoExts[i]; i++)
    {
        snprintf(buf, len, "%s/.dt/startup-logo.%s", style.home, logoExts[i]);
        if (lstat(buf, &st) == 0 && S_ISREG(st.st_mode))
            return True;
    }
    return False;
}

static const char *
LogoLabel(void)
{
    char path[1100];

    return LogoPath(path, sizeof(path)) ? MSG(330, "your own image")
                                        : MSG(331, "the desktop's");
}

static void
LogoRemove(void)
{
    char path[1100];
    int  i;

    for (i = 0; logoExts[i]; i++)
    {
        snprintf(path, sizeof(path), "%s/.dt/startup-logo.%s", style.home,
                 logoExts[i]);
        (void) unlink(path);
    }
}

/* Copy an image to ~/.dt/startup-logo.EXT (EXT from its name). */
static Boolean
LogoInstall(const char *src, const char **why)
{
    const char *dot = strrchr(src, '.'), *ext = NULL;
    char        dst[1100], tmp[1120], buf[8192];
    struct stat st;
    Pixmap      pm;
    int         in, out, i;
    ssize_t     n;
    off_t       total = 0;

    *why = MSG(332, "Choose a PNG, XPM or JPEG image.");
    for (i = 0; dot && logoExts[i]; i++)
        if (strcasecmp(dot + 1, logoExts[i]) == 0)
            ext = logoExts[i];
    if (dot && strcasecmp(dot + 1, "jpeg") == 0)
        ext = "jpg";
    if (!ext || stat(src, &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_size <= 0 || st.st_size > LOGO_MAX_BYTES)
        return False;

    /* one the startup screen can show: Motif reads it, and not too big */
    pm = XmGetPixmap(style.screen, (char *) src, BlackPixelOfScreen(style.screen),
                     WhitePixelOfScreen(style.screen));
    if (pm == XmUNSPECIFIED_PIXMAP)
        return False;
    {
        Window r;
        int x, y;
        unsigned int w, h, bw, d;
        Boolean ok = XGetGeometry(style.display, pm, &r, &x, &y, &w, &h,
                                  &bw, &d) &&
                     w <= LOGO_MAX_SIDE && h <= LOGO_MAX_SIDE;

        XmDestroyPixmap(style.screen, pm);
        if (!ok)
        {
            *why = MSG(333, "The image is too big: up to 256 by 256 pixels.");
            return False;
        }
    }

    *why = MSG(134, "The setting could not be changed.");
    snprintf(dst, sizeof(dst), "%s/.dt", style.home);
    (void) mkdir(dst, 0755);
    snprintf(dst, sizeof(dst), "%s/.dt/startup-logo.%s", style.home, ext);
    snprintf(tmp, sizeof(tmp), "%s.XXXXXX", dst);
    if ((in = open(src, O_RDONLY)) < 0)
        return False;
    if ((out = mkstemp(tmp)) < 0)
    {
        close(in);
        return False;
    }
    while ((n = read(in, buf, sizeof(buf))) > 0 && total <= LOGO_MAX_BYTES)
    {
        if (write(out, buf, n) != n)
        {
            n = -1;
            break;
        }
        total += n;
    }
    close(in);
    fchmod(out, 0644);
    if (close(out) != 0 || n < 0 || total > LOGO_MAX_BYTES)
    {
        unlink(tmp);
        return False;
    }
    LogoRemove();			/* one logo only, whatever its type */
    if (rename(tmp, dst) != 0)
    {
        unlink(tmp);
        return False;
    }
    return True;
}

static void
LogoFsbCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    XmFileSelectionBoxCallbackStruct *cb =
        (XmFileSelectionBoxCallbackStruct *) call_data;
    char       *file = NULL;
    const char *why;

    XtUnmanageChild(w);
    if (cb->reason != XmCR_OK || !cb->value)
        return;
    file = (char *) XmStringUnparse(cb->value, NULL, XmCHARSET_TEXT,
                                    XmCHARSET_TEXT, NULL, 0, XmOUTPUT_ALL);
    if (file && *file && LogoInstall(file, &why))
        InfoDialog(MSG(334, "Shown at startup from your next login."),
                   style.shell, False);
    else
        ErrDialog((char *) why, style.shell);
    XtFree(file);
    if (sesPanel)
        SesRefresh(sesPanel);
}

static void
LogoChooseFile(void)
{
    XmString t;
    char     dir[1100];
    const char *pics = getenv("XDG_PICTURES_DIR");

    if (!logoFsb)
    {
        logoFsb = XmCreateFileSelectionDialog(style.shell, "logoFile",
                                              NULL, 0);
        XtAddCallback(logoFsb, XmNokCallback, LogoFsbCB, NULL);
        XtAddCallback(logoFsb, XmNcancelCallback, LogoFsbCB, NULL);
        XtUnmanageChild(XmFileSelectionBoxGetChild(logoFsb,
                                                   XmDIALOG_HELP_BUTTON));
        XtVaSetValues(XtParent(logoFsb), XmNtitle,
                      MSG(335, "Settings - Startup Logo"), NULL);
        snprintf(dir, sizeof(dir), "%s/Pictures", style.home);
        if (pics && *pics)
            snprintf(dir, sizeof(dir), "%s", pics);
        if (access(dir, R_OK) != 0)
            snprintf(dir, sizeof(dir), "%s", style.home);
        t = XmStringCreateLocalized(dir);
        XtVaSetValues(logoFsb, XmNdirectory, t, NULL);
        XmStringFree(t);
    }
    XtManageChild(logoFsb);
}

static void
LogoChosen(const char *choice, XtPointer data)
{
    if (strcmp(choice, MSG(336, "Your own image...")) == 0)
    {
        LogoChooseFile();
        return;
    }
    LogoRemove();
    if (sesPanel)
        SesRefresh(sesPanel);
}

static void
LogoChoose(void)
{
    static char own[160], desk[160];
    char *items[2];

    snprintf(desk, sizeof(desk), "%s", MSG(337, "The desktop's (see Name "
                                               "and logo)"));
    snprintf(own, sizeof(own), "%s", MSG(336, "Your own image..."));
    items[0] = desk;
    items[1] = own;
    Choose(MSG(338, "Startup logo"),
           MSG(339, "The logo on the startup screen (PNG, XPM or JPEG, up "
                    "to 256 by 256 pixels):"),
           items, 2, LogoChosen, NULL);
}

static Panel *
DpMake(Widget shell)
{
    Panel *p = PanelCreate(shell, "displaysDialog",
                           MSG(173, "Settings - Displays"),
                           MSG(281, "Night light"));

    p->refresh = DpRefresh;
    XmToggleButtonGadgetSetState(p->toggle, NlGet("on", 0) == 1, False);
    XtAddCallback(p->toggle, XmNvalueChangedCallback, NlToggleCB, (XtPointer) p);
    PanelButton(p, MSG(174, "Extend"), DpExtendCB);
    PanelButton(p, MSG(175, "Mirror"), DpMirrorCB);
    PanelButton(p, MSG(176, "Only This One"), DpOnlyCB);
    PanelButton(p, MSG(177, "Make Primary"), DpPrimaryCB);
    PanelButton(p, MSG(178, "Arrange..."), DpArrangeCB);
    PanelButton(p, MSG(282, "Night Hours..."), NlHoursCB);
    PanelButton(p, MSG(283, "Warmth..."), NlWarmthCB);
    PanelButton(p, MSG(306, "Scale..."), ScaleCB);
    return p;
}

void
popup_displaysBB(Widget shell)
{
    ShowPanel(&dpPanel, DpMake);
}

/* ------------------------------------------------------------------ */
/* Sound: output and input devices (PulseAudio / PipeWire's pactl)     */
/* ------------------------------------------------------------------ */

static Panel *snPanel;
static char   snDefSink[256], snDefSource[256];

/* "Name:" / "Description:" pairs of "pactl list sinks|sources". */
static void
SnAdd(Panel *p, char *text, const char *kind, const char *def)
{
    char *line, name[256] = "", label[600];

    while ((line = NextLine(&text)) != NULL)
    {
        while (*line == ' ' || *line == '\t')
            line++;
        if (strncmp(line, "Name: ", 6) == 0)
            snprintf(name, sizeof(name), "%s", line + 6);
        else if (strncmp(line, "Description: ", 13) == 0 && name[0] &&
                 !strstr(name, ".monitor"))
        {
            snprintf(label, sizeof(label), "%s %s: %s",
                     strcmp(name, def) == 0 ? "(*)" : "( )", kind, line + 13);
            PanelAddItem(p, label, name, kind);
            name[0] = '\0';
        }
    }
}

static void
SnSourcesDone(int rc, char *output, XtPointer data)
{
    Panel *p = (Panel *) data;

    if (rc == 0)
        SnAdd(p, output, MSG(179, "Input"), snDefSource);
    PanelBusy(p, False);
    PanelSetStatus(p, p->nItems ? MSG(180,
        "Sound devices; (*) is the one in use:") :
        MSG(181, "No sound server (PipeWire or PulseAudio) answered."));
}

static void
SnSinksDone(int rc, char *output, XtPointer data)
{
    Panel *p = (Panel *) data;
    char  *argv[] = { "pactl", "list", "sources", NULL };

    if (rc == 0)
        SnAdd(p, output, MSG(182, "Output"), snDefSink);
    if (!SysCmdRun(argv, NULL, 15, SnSourcesDone, data))
        PanelBusy(p, False);
}

static void
SnInfoDone(int rc, char *output, XtPointer data)
{
    Panel *p = (Panel *) data;
    char  *line, *text = output;
    char  *argv[] = { "pactl", "list", "sinks", NULL };

    snDefSink[0] = snDefSource[0] = '\0';
    while ((line = NextLine(&text)) != NULL)
    {
        if (strncmp(line, "Default Sink: ", 14) == 0)
            snprintf(snDefSink, sizeof(snDefSink), "%s", line + 14);
        else if (strncmp(line, "Default Source: ", 16) == 0)
            snprintf(snDefSource, sizeof(snDefSource), "%s", line + 16);
    }
    if (!SysCmdRun(argv, NULL, 15, SnSinksDone, data))
        PanelBusy(p, False);
}

static void
SnRefresh(Panel *p)
{
    char *argv[] = { "pactl", "info", NULL };

    PanelClearItems(p);
    PanelBusy(p, True);
    if (!SysCmdRun(argv, NULL, 15, SnInfoDone, (XtPointer) p))
    {
        PanelBusy(p, False);
        PanelSetStatus(p, MSG(181, "No sound server (PipeWire or PulseAudio) answered."));
    }
}

static void
SnDefaultCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p);
    char  *argv[] = { "pactl", NULL, NULL, NULL };

    if (row < 0)
        return;
    argv[1] = strcmp(p->extra[row], MSG(179, "Input")) == 0 ?
              "set-default-source" : "set-default-sink";
    argv[2] = p->keys[row];
    Run(p, argv);
}

static void
SnKeyCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    char *argv[] = { CDE_INSTALLATION_TOP "/bin/dthwkeys", NULL, NULL };

    argv[1] = (char *) client_data;
    (void) SysCmdRun(argv, NULL, 10, NULL, NULL);
}

static void
SnMixerCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Launch1(CDE_INSTALLATION_TOP "/bin/dtmixer", NULL);
}

static Panel *
SnMake(Widget shell)
{
    Panel *p = PanelCreate(shell, "soundDialog", MSG(183, "Settings - Sound"),
                           NULL);
    Widget b;

    p->refresh = SnRefresh;
    PanelButton(p, MSG(184, "Use This One"), SnDefaultCB);
    b = PanelButton(p, MSG(185, "Volume Down"), SnKeyCB);
    XtRemoveAllCallbacks(b, XmNactivateCallback);
    XtAddCallback(b, XmNactivateCallback, SnKeyCB, (XtPointer) "volume-down");
    b = PanelButton(p, MSG(186, "Volume Up"), SnKeyCB);
    XtRemoveAllCallbacks(b, XmNactivateCallback);
    XtAddCallback(b, XmNactivateCallback, SnKeyCB, (XtPointer) "volume-up");
    b = PanelButton(p, MSG(187, "Mute"), SnKeyCB);
    XtRemoveAllCallbacks(b, XmNactivateCallback);
    XtAddCallback(b, XmNactivateCallback, SnKeyCB, (XtPointer) "volume-mute");
    PanelButton(p, MSG(188, "Mixer..."), SnMixerCB);
    XtAddCallback(p->list, XmNdefaultActionCallback, SnDefaultCB, (XtPointer) p);
    return p;
}

void
popup_soundBB(Widget shell)
{
    ShowPanel(&snPanel, SnMake);
}

/* ------------------------------------------------------------------ */
/* Controllers: game controllers (joysticks, gamepads)                 */
/* ------------------------------------------------------------------ */

static Panel *ctPanel;

/* A controller's battery, when the system reports it. */
static void
CtBattery(const char *name, char *out, size_t len)
{
    DIR           *d = opendir("/sys/class/power_supply");
    struct dirent *e;

    out[0] = '\0';
    if (!d)
        return;
    while ((e = readdir(d)) != NULL)
    {
        char  path[600], model[256] = "", cap[16] = "";
        FILE *fp;
        Boolean device;

        if (e->d_name[0] == '.')
            continue;
        snprintf(path, sizeof(path), "/sys/class/power_supply/%s/scope",
                 e->d_name);
        device = False;
        if ((fp = fopen(path, "r")) != NULL)
        {
            char s[32] = "";

            if (fgets(s, sizeof(s), fp) && strncmp(s, "Device", 6) == 0)
                device = True;
            fclose(fp);
        }
        if (!device)
            continue;
        snprintf(path, sizeof(path),
                 "/sys/class/power_supply/%s/model_name", e->d_name);
        if ((fp = fopen(path, "r")) != NULL)
        {
            if (!fgets(model, sizeof(model), fp))
                model[0] = '\0';
            fclose(fp);
        }
        model[strcspn(model, "\n")] = '\0';
        snprintf(path, sizeof(path), "/sys/class/power_supply/%s/capacity",
                 e->d_name);
        if ((fp = fopen(path, "r")) != NULL)
        {
            if (!fgets(cap, sizeof(cap), fp))
                cap[0] = '\0';
            fclose(fp);
        }
        cap[strcspn(cap, "\n")] = '\0';
        if (cap[0] && (strstr(e->d_name, "controller") ||
                       (model[0] && strstr(name, model))))
        {
            snprintf(out, len, "%s %s%%", MSG(189, ", battery"), cap);
            break;
        }
    }
    closedir(d);
}

static void
CtRefresh(Panel *p)
{
    FILE *fp = fopen("/proc/bus/input/devices", "r");
    char  line[512], name[256] = "", label[700], bat[64];
    int   found = 0;

    PanelClearItems(p);
    if (fp)
    {
        while (fgets(line, sizeof(line), fp))
        {
            line[strcspn(line, "\n")] = '\0';
            if (strncmp(line, "N: Name=", 8) == 0)
            {
                char *s = line + 8;
                size_t n;

                if (*s == '"')
                    s++;
                snprintf(name, sizeof(name), "%s", s);
                n = strlen(name);
                if (n && name[n - 1] == '"')
                    name[n - 1] = '\0';
            }
            else if (strncmp(line, "H: Handlers=", 12) == 0 && name[0])
            {
                char *js = strstr(line, "js");

                if (js && isdigit((unsigned char) js[2]))
                {
                    char dev[32];
                    int  num = atoi(js + 2);

                    snprintf(dev, sizeof(dev), "/dev/input/js%d", num);
                    CtBattery(name, bat, sizeof(bat));
                    snprintf(label, sizeof(label), "%s   (%s%s)", name, dev, bat);
                    PanelAddItem(p, label, dev, name);
                    found++;
                }
                name[0] = '\0';
            }
        }
        fclose(fp);
    }
    PanelSetStatus(p, found ? MSG(190, "Game controllers connected now:") :
        MSG(191, "No game controller is connected (plug one in, or pair it "
                 "under Bluetooth)."));
}

static void
CtTestCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p);
    char   cmd[300];

    if (Launch1("jstest-gtk", NULL))
        return;
    if (row < 0)
        row = 0;
    if (p->nItems == 0)
        return;
    if (SysCmdHave("jstest"))
        snprintf(cmd, sizeof(cmd), "jstest --normal '%s'", p->keys[row]);
    else if (SysCmdHave("evtest"))
        snprintf(cmd, sizeof(cmd), "evtest");
    else
    {
        ErrDialog(MSG(192, "Install jstest-gtk (or the joystick package) "
                           "to test controllers."), style.shell);
        return;
    }
    /* the device name is ours (/dev/input/jsN), safe to quote */
    SysCmdTerminal(MSG(193, "Controller Test"), cmd);
}

static void
CtMapCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    static const char *const mappers[] = { "antimicrox", "AntiMicroX",
                                           "qjoypad", "sc-controller", NULL };
    const char *m = FirstHave(mappers);

    if (!m || !Launch1(m, NULL))
        ErrDialog(MSG(194, "Install AntiMicroX to use a controller as a mouse "
                           "and keyboard, or to change its buttons."),
                  style.shell);
}

static void
CtBluetoothCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    popup_bluetoothBB(style.shell);
}

static void
CtRefreshCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    CtRefresh((Panel *) client_data);
}

static Panel *
CtMake(Widget shell)
{
    Panel *p = PanelCreate(shell, "controllersDialog",
                           MSG(195, "Settings - Controllers"), NULL);

    p->refresh = CtRefresh;
    PanelButton(p, MSG(196, "Test..."), CtTestCB);
    PanelButton(p, MSG(197, "Buttons and Mouse..."), CtMapCB);
    if (SysCmdHave("bluetoothctl"))
        PanelButton(p, MSG(198, "Pair..."), CtBluetoothCB);
    PanelButton(p, MSG(199, "Refresh"), CtRefreshCB);
    XtAddCallback(p->list, XmNdefaultActionCallback, CtTestCB, (XtPointer) p);
    return p;
}

void
popup_controllersBB(Widget shell)
{
    ShowPanel(&ctPanel, CtMake);
}

/* ------------------------------------------------------------------ */
/* Users: your account, and the system's user tool                     */
/* ------------------------------------------------------------------ */

static Panel *usPanel;

static void
UsRefresh(Panel *p)
{
    struct passwd *pw = getpwuid(getuid());
    char   full[256] = "", groups[600] = "", buf[700], face[1100];
    gid_t  list[64];
    int    n = 64, i;

    PanelClearItems(p);
    if (!pw)
        return;
    snprintf(full, sizeof(full), "%s", pw->pw_gecos ? pw->pw_gecos : "");
    full[strcspn(full, ",")] = '\0';
    ValueRow(p, MSG(200, "User name"), pw->pw_name, "name");
    ValueRow(p, MSG(201, "Full name"), full[0] ? full : "-", "full");
    ValueRow(p, MSG(202, "Home folder"), pw->pw_dir, "home");
    ValueRow(p, MSG(203, "Shell"), pw->pw_shell, "shell");
    if (getgrouplist(pw->pw_name, pw->pw_gid, list, &n) >= 0)
        for (i = 0; i < n; i++)
        {
            struct group *g = getgrgid(list[i]);

            if (g && strlen(groups) + strlen(g->gr_name) + 3 < sizeof(groups))
            {
                if (groups[0])
                    strcat(groups, ", ");
                strcat(groups, g->gr_name);
            }
        }
    ValueRow(p, MSG(204, "Groups"), groups[0] ? groups : "-", "groups");
    snprintf(face, sizeof(face), "%s/.face", pw->pw_dir);
    snprintf(buf, sizeof(buf), "%s", access(face, R_OK) == 0 ? face :
             MSG(205, "none (Change Picture... sets ~/.face)"));
    ValueRow(p, MSG(206, "Picture"), buf, "face");
    PanelSetStatus(p, MSG(207, "Your account:"));
}

static void
UsPasswordCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    SysCmdTerminal(MSG(208, "Change Password"), "passwd");
}

static void
UsNameCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    SysCmdTerminal(MSG(209, "Change Full Name"), "chfn");
}

/* ~/.face (and ~/.face.icon) from a picture: login screens and other
 * desktops show it. */
static void
UsPictureChosen(const char *file, XtPointer data)
{
    Panel *p = (Panel *) data;
    char   face[1100], icon[1100];
    char  *argv[] = { "cp", "--", (char *) file, face, NULL };
    char  *argv2[] = { "ln", "-sf", ".face", icon, NULL };

    if (access(file, R_OK) != 0)
    {
        ErrDialog(MSG(210, "That picture cannot be read."), style.shell);
        return;
    }
    snprintf(face, sizeof(face), "%s/.face", style.home);
    snprintf(icon, sizeof(icon), "%s/.face.icon", style.home);
    Run(NULL, argv);
    Run(p, argv2);
}

static void
UsPictureCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    char *argv[] = { "sh", "-c",
        "for d in \"$HOME/Pictures\" /usr/share/pixmaps/faces "
        "/usr/share/plasma/avatars /usr/share/pixmaps; do "
        "[ -d \"$d\" ] && find \"$d\" -maxdepth 2 -type f \\( -iname '*.png' "
        "-o -iname '*.jpg' -o -iname '*.jpeg' \\) 2>/dev/null | head -200; "
        "done", NULL };

    ChooseFromCommand(argv, MSG(211, "Change Picture"),
                      MSG(212, "Pictures (or type the full path of one):"),
                      UsPictureChosen, client_data);
}

static void
UsManageCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    static const char *const tools[] = { "users-admin", "kuser",
        "mate-user-admin", "lxqt-admin-user", "system-config-users",
        "gnome-control-center", NULL };
    const char *t = FirstHave(tools);

    if (t && strcmp(t, "gnome-control-center") == 0)
    {
        if (Launch1(t, "user-accounts"))
            return;
    }
    else if (t && Launch1(t, NULL))
        return;
    SysCmdTerminal(MSG(213, "Users"),
        "echo 'Accounts on this computer:'; "
        "awk -F: '$3 >= 1000 && $3 < 60000 { print \"  \" $1 \"  (\" $5 \")\" }' /etc/passwd; "
        "echo; echo 'Add one with:    sudo adduser NAME   (or: sudo useradd -m NAME)'; "
        "echo 'Remove one with: sudo deluser NAME   (or: sudo userdel NAME)'");
}

static Panel *
UsMake(Widget shell)
{
    Panel *p = PanelCreate(shell, "usersDialog", MSG(214, "Settings - Users"),
                           NULL);

    p->refresh = UsRefresh;
    PanelButton(p, MSG(215, "Change Password..."), UsPasswordCB);
    PanelButton(p, MSG(216, "Change Name..."), UsNameCB);
    PanelButton(p, MSG(217, "Change Picture..."), UsPictureCB);
    PanelButton(p, MSG(218, "Other Users..."), UsManageCB);
    return p;
}

void
popup_usersBB(Widget shell)
{
    ShowPanel(&usPanel, UsMake);
}

/* ------------------------------------------------------------------ */
/* Region: language, formats (~/.dtprofile), time zone, clock sync     */
/* ------------------------------------------------------------------ */

static Panel *rgPanel;
static char   rgZone[128], rgNtp[16];

/* Set or remove "NAME=value; export NAME" in ~/.dt/region, which
 * Xsession sources at login (0070.dtmodern). */
static Boolean
RgSet(const char *name, const char *value)
{
    char   path[1100], tmp[1100], line[512];
    FILE  *in, *out;
    size_t n = strlen(name);

    snprintf(path, sizeof(path), "%s/.dt/region", style.home);
    snprintf(tmp, sizeof(tmp), "%s.new", path);
    if ((out = fopen(tmp, "w")) == NULL)
        return False;
    if ((in = fopen(path, "r")) != NULL)
    {
        while (fgets(line, sizeof(line), in))
            if (!(strncmp(line, name, n) == 0 && line[n] == '='))
                fputs(line, out);
        fclose(in);
    }
    else
        fputs("# Settings > Region: read at login. Changes here are kept.\n", out);
    if (value && *value)
    {
        /* locale names: letters, digits, _ . @ - only */
        const char *c;

        for (c = value; *c; c++)
            if (!isalnum((unsigned char) *c) && !strchr("_.@-", *c))
            {
                fclose(out);
                unlink(tmp);
                return False;
            }
        fprintf(out, "%s=%s; export %s\n", name, value, name);
    }
    if (fclose(out) != 0)
        return False;
    return rename(tmp, path) == 0;
}

static char *
RgRead(const char *name, char *out, size_t len)
{
    char  path[1100], line[512];
    FILE *fp;
    size_t n = strlen(name);

    out[0] = '\0';
    snprintf(path, sizeof(path), "%s/.dt/region", style.home);
    if ((fp = fopen(path, "r")) != NULL)
    {
        while (fgets(line, sizeof(line), fp))
            if (strncmp(line, name, n) == 0 && line[n] == '=')
            {
                snprintf(out, len, "%s", line + n + 1);
                out[strcspn(out, ";\n")] = '\0';
            }
        fclose(fp);
    }
    return out;
}

static void
RgTimeDone(int rc, char *output, XtPointer data)
{
    Panel *p = (Panel *) data;
    char  *line, *text = output, lang[128], fmt[128], v[300];
    const char *cur;

    rgZone[0] = rgNtp[0] = '\0';
    while (rc == 0 && (line = NextLine(&text)) != NULL)
    {
        if (strncmp(line, "Timezone=", 9) == 0)
            snprintf(rgZone, sizeof(rgZone), "%s", line + 9);
        else if (strncmp(line, "NTP=", 4) == 0)
            snprintf(rgNtp, sizeof(rgNtp), "%s", line + 4);
    }
    if (!rgZone[0])
    {
        /* no timedatectl: /etc/localtime's link, or TZ */
        char lt[512];
        ssize_t k = readlink("/etc/localtime", lt, sizeof(lt) - 1);

        if (k > 0)
        {
            lt[k] = '\0';
            snprintf(rgZone, sizeof(rgZone), "%s",
                     strstr(lt, "zoneinfo/") ? strstr(lt, "zoneinfo/") + 9 : lt);
        }
        else if (getenv("TZ"))
            snprintf(rgZone, sizeof(rgZone), "%s", getenv("TZ"));
    }
    PanelClearItems(p);
    RgRead("LANG", lang, sizeof(lang));
    cur = getenv("LANG");
    snprintf(v, sizeof(v), "%s%s", lang[0] ? lang : (cur ? cur : "C"),
             lang[0] ? MSG(219, "  (from the next login)") : "");
    ValueRow(p, MSG(220, "Language"), v, "LANG");
    RgRead("LC_TIME", fmt, sizeof(fmt));
    snprintf(v, sizeof(v), "%s", fmt[0] ? fmt : MSG(221, "as the language"));
    ValueRow(p, MSG(222, "Dates and times"), v, "LC_TIME");
    RgRead("LC_NUMERIC", fmt, sizeof(fmt));
    snprintf(v, sizeof(v), "%s", fmt[0] ? fmt : MSG(221, "as the language"));
    ValueRow(p, MSG(223, "Numbers"), v, "LC_NUMERIC");
    RgRead("LC_MONETARY", fmt, sizeof(fmt));
    snprintf(v, sizeof(v), "%s", fmt[0] ? fmt : MSG(221, "as the language"));
    ValueRow(p, MSG(224, "Currency"), v, "LC_MONETARY");
    RgRead("LC_PAPER", fmt, sizeof(fmt));
    snprintf(v, sizeof(v), "%s", fmt[0] ? fmt : MSG(221, "as the language"));
    ValueRow(p, MSG(225, "Paper size"), v, "LC_PAPER");
    ValueRow(p, MSG(226, "Time zone"), rgZone[0] ? rgZone : "?", "zone");
    if (rgNtp[0])
        ValueRow(p, MSG(227, "Set the clock from the Internet"),
                 strcmp(rgNtp, "yes") == 0 ? MSG(228, "yes") : MSG(229, "no"),
                 "ntp");
    PanelBusy(p, False);
    PanelSetStatus(p, MSG(230, "Language, formats and time:"));
}

static void
RgRefresh(Panel *p)
{
    char *argv[] = { "timedatectl", "show", NULL };

    PanelBusy(p, True);
    if (!SysCmdRun(argv, NULL, 15, RgTimeDone, (XtPointer) p))
        RgTimeDone(1, "", (XtPointer) p);
}

static char rgChoosing[32];

static void
RgLocaleChosen(const char *choice, XtPointer data)
{
    Panel *p = (Panel *) data;
    const char *v = choice;

    if (strcmp(choice, MSG(221, "as the language")) == 0)
        v = NULL;
    if (!RgSet(rgChoosing, v))
        ErrDialog(MSG(150, "The change could not be made:"), style.shell);
    RgRefresh(p);
}

static void
RgZoneChosen(const char *choice, XtPointer data)
{
    char *argv[] = { "timedatectl", "set-timezone", (char *) choice, NULL };

    Run((Panel *) data, argv);
}

static void
RgChangeCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p);
    const char *k;

    if (row < 0)
        return;
    k = p->keys[row];
    if (strcmp(k, "zone") == 0)
    {
        char *argv[] = { "timedatectl", "list-timezones", NULL };

        ChooseFromCommand(argv, MSG(231, "Time Zone"),
                          MSG(232, "Time zones (type to narrow):"),
                          RgZoneChosen, (XtPointer) p);
    }
    else if (strcmp(k, "ntp") == 0)
    {
        char *argv[] = { "timedatectl", "set-ntp",
                         strcmp(rgNtp, "yes") == 0 ? "false" : "true", NULL };

        Run(p, argv);
    }
    else
    {
        /* the installed locales, UTF-8 ones */
        char *argv[] = { "sh", "-c",
            "locale -a 2>/dev/null | grep -i -E 'utf-?8' | "
            "sed 's/\\.utf8$/.UTF-8/; s/\\.utf-8$/.UTF-8/' | sort -u", NULL };

        snprintf(rgChoosing, sizeof(rgChoosing), "%s", k);
        ChooseFromCommand(argv, MSG(233, "Language and Formats"),
            MSG(234, "Installed languages (add more with your system's "
                     "locale tools):"), RgLocaleChosen, (XtPointer) p);
    }
}

static void
RgDefaultCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p);

    if (row < 0 || p->keys[row][0] != 'L')
        return;
    RgSet(p->keys[row], NULL);
    RgRefresh(p);
}

static Panel *
RgMake(Widget shell)
{
    Panel *p = PanelCreate(shell, "regionDialog", MSG(235, "Settings - Region"),
                           NULL);

    p->refresh = RgRefresh;
    PanelButton(p, MSG(64, "Change..."), RgChangeCB);
    PanelButton(p, MSG(68, "Reset"), RgDefaultCB);
    XtAddCallback(p->list, XmNdefaultActionCallback, RgChangeCB, (XtPointer) p);
    return p;
}

void
popup_regionBB(Widget shell)
{
    ShowPanel(&rgPanel, RgMake);
}

/* ------------------------------------------------------------------ */
/* Input: keyboard layouts and options (setxkbmap; ~/.dt/keyboard)     */
/* ------------------------------------------------------------------ */

static Panel *inPanel;

typedef struct {
    char layouts[128], variants[128], options[256];
} Kbd;

static Kbd inKbd;

static void
InWrite(void)
{
    char  path[1100], tmp[1100];
    FILE *fp;

    snprintf(path, sizeof(path), "%s/.dt/keyboard", style.home);
    snprintf(tmp, sizeof(tmp), "%s.new", path);
    if ((fp = fopen(tmp, "w")) == NULL)
        return;
    fprintf(fp, "# Settings > Input: applied at login with setxkbmap.\n"
            "layout=%s\nvariant=%s\noptions=%s\n",
            inKbd.layouts, inKbd.variants, inKbd.options);
    if (fclose(fp) == 0)
        rename(tmp, path);
}

static void
InApply(Panel *p)
{
    /* -option "" clears, then the chosen ones */
    char *argv[12];
    int   n = 0;

    argv[n++] = "setxkbmap";
    argv[n++] = "-layout"; argv[n++] = inKbd.layouts[0] ? inKbd.layouts : "us";
    argv[n++] = "-variant"; argv[n++] = inKbd.variants;
    argv[n++] = "-option"; argv[n++] = "";
    if (inKbd.options[0])
    {
        argv[n++] = "-option";
        argv[n++] = inKbd.options;
    }
    argv[n] = NULL;
    InWrite();
    Run(p, argv);
}

static void
InQueryDone(int rc, char *output, XtPointer data)
{
    Panel *p = (Panel *) data;
    char  *line, *text = output, *l, *v, *ls = NULL, *vs = NULL, buf[300];
    int    i = 0;

    memset(&inKbd, 0, sizeof(inKbd));
    while ((line = NextLine(&text)) != NULL)
    {
        if (strncmp(line, "layout:", 7) == 0)
            snprintf(inKbd.layouts, sizeof(inKbd.layouts), "%s", line + 7 + strspn(line + 7, " "));
        else if (strncmp(line, "variant:", 8) == 0)
            snprintf(inKbd.variants, sizeof(inKbd.variants), "%s", line + 8 + strspn(line + 8, " "));
        else if (strncmp(line, "options:", 8) == 0)
            snprintf(inKbd.options, sizeof(inKbd.options), "%s", line + 8 + strspn(line + 8, " "));
    }
    PanelClearItems(p);
    {
        char lay[128], var[128];

        snprintf(lay, sizeof(lay), "%s", inKbd.layouts);
        snprintf(var, sizeof(var), "%s", inKbd.variants);
        for (l = strtok_r(lay, ",", &ls), v = strtok_r(var, ",", &vs); l;
             l = strtok_r(NULL, ",", &ls), v = v ? strtok_r(NULL, ",", &vs) : NULL)
        {
            char key[16];

            snprintf(buf, sizeof(buf), "%s %d: %s%s%s%s", MSG(236, "Layout"),
                     i + 1, l, v && *v ? " (" : "", v && *v ? v : "",
                     v && *v ? ")" : "");
            snprintf(key, sizeof(key), "L%d", i);
            PanelAddItem(p, buf, key, l);
            i++;
        }
    }
    ValueRow(p, MSG(237, "Switch layouts with"),
             strstr(inKbd.options, "grp:win_space_toggle") ? "Windows+Space" :
             strstr(inKbd.options, "grp:alt_shift_toggle") ? "Alt+Shift" :
             strstr(inKbd.options, "grp:ctrl_shift_toggle") ? "Ctrl+Shift" :
             MSG(238, "(no keys)"), "grp");
    ValueRow(p, MSG(239, "Caps Lock"),
             strstr(inKbd.options, "ctrl:nocaps") ? MSG(240, "another Ctrl") :
             strstr(inKbd.options, "caps:escape") ? MSG(241, "Escape") :
             MSG(242, "Caps Lock"), "caps");
    ValueRow(p, MSG(243, "Compose key (accents: Compose, then ' and e)"),
             strstr(inKbd.options, "compose:ralt") ? MSG(244, "Right Alt") :
             strstr(inKbd.options, "compose:menu") ? MSG(245, "Menu") :
             MSG(246, "none"), "compose");
    PanelBusy(p, False);
    PanelSetStatus(p, MSG(247, "Keyboard layouts (the first is the usual one):"));
}

static void
InRefresh(Panel *p)
{
    char *argv[] = { "setxkbmap", "-query", NULL };

    PanelBusy(p, True);
    if (!SysCmdRun(argv, NULL, 15, InQueryDone, (XtPointer) p))
    {
        PanelBusy(p, False);
        PanelSetStatus(p, MSG(248, "setxkbmap is not installed."));
    }
}

/* Replace the xkb options of one group ("grp:", "ctrl:nocaps"...) */
static void
InOption(const char *prefixes, const char *value)
{
    char  out[256] = "", opts[256], *o, *save = NULL;

    snprintf(opts, sizeof(opts), "%s", inKbd.options);
    for (o = strtok_r(opts, ",", &save); o; o = strtok_r(NULL, ",", &save))
    {
        char pre[64];
        const char *p = prefixes;
        Boolean drop = False;

        while (*p)
        {
            size_t n = strcspn(p, " ");

            snprintf(pre, sizeof(pre), "%.*s", (int) n, p);
            if (strncmp(o, pre, strlen(pre)) == 0)
                drop = True;
            p += n;
            while (*p == ' ')
                p++;
        }
        if (!drop && strlen(out) + strlen(o) + 2 < sizeof(out))
        {
            if (out[0])
                strcat(out, ",");
            strcat(out, o);
        }
    }
    if (value && *value && strlen(out) + strlen(value) + 2 < sizeof(out))
    {
        if (out[0])
            strcat(out, ",");
        strcat(out, value);
    }
    snprintf(inKbd.options, sizeof(inKbd.options), "%s", out);
}

static void
InLayoutChosen(const char *choice, XtPointer data)
{
    char code[64];
    const char *c;

    /* "es  Spanish" -> es */
    sscanf(choice, "%63s", code);
    for (c = code; *c; c++)
        if (!isalnum((unsigned char) *c) && *c != '_' && *c != '-')
            return;
    if (strlen(inKbd.layouts) + strlen(code) + 2 >= sizeof(inKbd.layouts) ||
        strlen(inKbd.variants) + 2 >= sizeof(inKbd.variants))
        return;
    if (inKbd.layouts[0])
    {
        strcat(inKbd.layouts, ",");
        strcat(inKbd.variants, ",");
    }
    strcat(inKbd.layouts, code);
    /* a second layout needs keys to switch */
    if (strchr(inKbd.layouts, ',') && !strstr(inKbd.options, "grp:"))
        InOption("grp:", "grp:win_space_toggle");
    InApply((Panel *) data);
}

static void
InAddCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    char *argv[] = { "sh", "-c",
        "for f in /usr/share/X11/xkb/rules/evdev.lst "
        "/usr/X11R6/lib/X11/xkb/rules/xorg.lst "
        "/usr/local/share/X11/xkb/rules/evdev.lst; do "
        "[ -r \"$f\" ] && { sed -n '/^! layout/,/^!/p' \"$f\" | "
        "grep -v '^!'; break; }; done", NULL };

    ChooseFromCommand(argv, MSG(249, "Add Layout"),
                      MSG(250, "Keyboard layouts (type to narrow):"),
                      InLayoutChosen, client_data);
}

static void
InRemoveCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p), idx, i, nl = 0, nv = 0, kept = 0;
    char   lay[128], var[128], outL[128] = "", outV[128] = "";
    char  *ls[16], *vs[16], *c;

    if (row < 0 || p->keys[row][0] != 'L')
        return;
    idx = atoi(p->keys[row] + 1);
    if (!strchr(inKbd.layouts, ','))
    {
        ErrDialog(MSG(251, "The last layout cannot be removed."), style.shell);
        return;
    }
    /* split at commas, keeping empty fields (variants may be empty) */
    snprintf(lay, sizeof(lay), "%s", inKbd.layouts);
    snprintf(var, sizeof(var), "%s", inKbd.variants);
    ls[nl++] = lay;
    for (c = lay; *c && nl < 16; c++)
        if (*c == ',') { *c = '\0'; ls[nl++] = c + 1; }
    vs[nv++] = var;
    for (c = var; *c && nv < 16; c++)
        if (*c == ',') { *c = '\0'; vs[nv++] = c + 1; }
    for (i = 0; i < nl; i++)
    {
        if (i == idx)
            continue;
        if (kept++)
        {
            strcat(outL, ",");
            strcat(outV, ",");
        }
        strcat(outL, ls[i]);
        strcat(outV, i < nv ? vs[i] : "");
    }
    snprintf(inKbd.layouts, sizeof(inKbd.layouts), "%s", outL);
    snprintf(inKbd.variants, sizeof(inKbd.variants), "%s", outV);
    InApply(p);
}

static void
InChangeCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p);
    const char *k;

    if (row < 0)
        return;
    k = p->keys[row];
    if (strcmp(k, "grp") == 0)
        InOption("grp:", strstr(inKbd.options, "grp:win_space_toggle") ?
                 "grp:alt_shift_toggle" :
                 strstr(inKbd.options, "grp:alt_shift_toggle") ?
                 "grp:ctrl_shift_toggle" :
                 strstr(inKbd.options, "grp:ctrl_shift_toggle") ? "" :
                 "grp:win_space_toggle");
    else if (strcmp(k, "caps") == 0)
        InOption("ctrl:nocaps caps:", strstr(inKbd.options, "ctrl:nocaps") ?
                 "caps:escape" : strstr(inKbd.options, "caps:escape") ? "" :
                 "ctrl:nocaps");
    else if (strcmp(k, "compose") == 0)
        InOption("compose:", strstr(inKbd.options, "compose:ralt") ?
                 "compose:menu" : strstr(inKbd.options, "compose:menu") ? "" :
                 "compose:ralt");
    else
    {
        InAddCB(w, client_data, call_data);
        return;
    }
    InApply(p);
    Reselect(p, row);
}

static Panel *
InMake(Widget shell)
{
    Panel *p = PanelCreate(shell, "inputDialog", MSG(252, "Settings - Input"),
                           NULL);

    p->refresh = InRefresh;
    PanelButton(p, MSG(253, "Add Layout..."), InAddCB);
    PanelButton(p, MSG(59, "Remove"), InRemoveCB);
    PanelButton(p, MSG(87, "Change"), InChangeCB);
    XtAddCallback(p->list, XmNdefaultActionCallback, InChangeCB, (XtPointer) p);
    return p;
}

void
popup_inputBB(Widget shell)
{
    ShowPanel(&inPanel, InMake);
}

/* ------------------------------------------------------------------ */
/* Removable Media: USB drives, discs (dtmedia; ~/.dt/media)           */
/* ------------------------------------------------------------------ */

static Panel *mdPanel;

static Boolean
MdGet(const char *key, Boolean def)
{
    char  path[1100], line[128];
    FILE *fp;
    size_t n = strlen(key);
    Boolean v = def;

    snprintf(path, sizeof(path), "%s/.dt/media", style.home);
    if ((fp = fopen(path, "r")) == NULL)
        return def;
    while (fgets(line, sizeof(line), fp))
        if (strncmp(line, key, n) == 0 && line[n] == '=')
            v = line[n + 1] == '1';
    fclose(fp);
    return v;
}

static void
MdWrite(Boolean mount, Boolean open, Boolean notify)
{
    char  path[1100], tmp[1100];
    FILE *fp;

    snprintf(path, sizeof(path), "%s/.dt/media", style.home);
    snprintf(tmp, sizeof(tmp), "%s.new", path);
    if ((fp = fopen(tmp, "w")) == NULL)
        return;
    fprintf(fp, "# Settings > Removable Media (dtmedia)\n"
            "mount=%d\nopen=%d\nnotify=%d\n", mount, open, notify);
    if (fclose(fp) == 0)
        rename(tmp, path);
}

static void
MdRefresh(Panel *p)
{
    PanelClearItems(p);
    CheckRow(p, MdGet("mount", True),
             MSG(254, "Mount USB drives, memory cards and discs when inserted"),
             "mount");
    CheckRow(p, MdGet("open", True),
             MSG(255, "Open a File Manager window for them"), "open");
    CheckRow(p, MdGet("notify", True),
             MSG(256, "Say so in a notification (and when it is safe to "
                      "unplug)"), "notify");
    PanelAddItem(p, MSG(257, "[ ] Run programs found on them (autorun): "
                             "never, for your safety"), "autorun", "");
    PanelSetStatus(p, SysCmdHave("udisksctl") ? MSG(258,
        "When a drive is plugged in (changes apply at once):") :
        MSG(259, "udisks2 (udisksctl) is needed to mount drives."));
}

static void
MdChangeCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p);
    Boolean m = MdGet("mount", True), o = MdGet("open", True),
            n = MdGet("notify", True);
    char  *argv[] = { CDE_INSTALLATION_TOP "/bin/dtmedia", "restart", NULL };

    if (row < 0)
        return;
    if (strcmp(p->keys[row], "mount") == 0) m = !m;
    else if (strcmp(p->keys[row], "open") == 0) o = !o;
    else if (strcmp(p->keys[row], "notify") == 0) n = !n;
    else
        return;
    MdWrite(m, o, n);
    (void) SysCmdRun(argv, NULL, 10, NULL, NULL);
    MdRefresh(p);
    Reselect(p, row);
}

static Panel *
MdMake(Widget shell)
{
    Panel *p = PanelCreate(shell, "mediaDialog",
                           MSG(260, "Settings - Removable Media"), NULL);

    p->refresh = MdRefresh;
    PanelButton(p, MSG(87, "Change"), MdChangeCB);
    XtAddCallback(p->list, XmNdefaultActionCallback, MdChangeCB, (XtPointer) p);
    return p;
}

void
popup_mediaBB(Widget shell)
{
    ShowPanel(&mdPanel, MdMake);
}

/* ------------------------------------------------------------------ */
/* Window Borders: title bar buttons, border width (dtwm resources,    */
/* xfwm4's settings)                                                   */
/* ------------------------------------------------------------------ */

static Panel *wbPanel;

/* ~/.dt/window-borders: "buttons=all|nominimize|nomaximize|close" and
 * "border=thin|normal|thick" (what the page shows); dtwm gets them as
 * resources, xfwm4 its button layout through xfconf. */
static void
WbGet(char *buttons, size_t bl, char *border, size_t brl)
{
    char  path[1100], line[128];
    FILE *fp;

    snprintf(buttons, bl, "all");
    snprintf(border, brl, "normal");
    snprintf(path, sizeof(path), "%s/.dt/window-borders", style.home);
    if ((fp = fopen(path, "r")) == NULL)
        return;
    while (fgets(line, sizeof(line), fp))
    {
        line[strcspn(line, "\n")] = '\0';
        if (strncmp(line, "buttons=", 8) == 0)
            snprintf(buttons, bl, "%s", line + 8);
        else if (strncmp(line, "border=", 7) == 0)
            snprintf(border, brl, "%s", line + 7);
    }
    fclose(fp);
}

static void
WbApply(Panel *p, const char *buttons, const char *border)
{
    char  path[1100], tmp[1100], res[300];
    FILE *fp;
    const char *deco, *xfwm;
    int   width;

    snprintf(path, sizeof(path), "%s/.dt/window-borders", style.home);
    snprintf(tmp, sizeof(tmp), "%s.new", path);
    if ((fp = fopen(tmp, "w")) == NULL)
        return;
    fprintf(fp, "buttons=%s\nborder=%s\n", buttons, border);
    if (fclose(fp) != 0 || rename(tmp, path) != 0)
        return;

    /* dtwm: resources, kept with the session as Settings > Window's */
    deco = strcmp(buttons, "nominimize") == 0 ? "-minimize" :
           strcmp(buttons, "nomaximize") == 0 ? "-maximize" :
           strcmp(buttons, "close") == 0 ? "-minimize -maximize" : "all";
    width = strcmp(border, "thin") == 0 ? 2 :
            strcmp(border, "thick") == 0 ? 9 : 5;
    snprintf(res, sizeof(res), "Dtwm*clientDecoration: %s\n"
             "Dtwm*FrontPanel*clientDecoration: border\n"
             "Dtwm*resizeBorderWidth: %d\n", deco, width);
    _DtAddToResource(style.display, res);

    /* xfwm4: its button layout (menu | minimize, maximize, close) */
    xfwm = strcmp(buttons, "nominimize") == 0 ? "O|MC" :
           strcmp(buttons, "nomaximize") == 0 ? "O|HC" :
           strcmp(buttons, "close") == 0 ? "O|C" : "O|HMC";
    if (SysCmdHave("xfconf-query"))
    {
        char *argv[] = { "xfconf-query", "-c", "xfwm4", "-p",
                         "/general/button_layout", "-s", (char *) xfwm, NULL };
        (void) SysCmdRun(argv, NULL, 10, NULL, NULL);
    }
    _DtWmRestartNoConfirm(style.display,
                          RootWindow(style.display, style.screenNum));
}

static const char *
WbButtonsLabel(const char *b)
{
    if (strcmp(b, "nominimize") == 0)
        return MSG(261, "maximize and close");
    if (strcmp(b, "nomaximize") == 0)
        return MSG(262, "minimize and close");
    if (strcmp(b, "close") == 0)
        return MSG(263, "close only");
    return MSG(264, "minimize, maximize and close");
}

static void
WbRefresh(Panel *p)
{
    char b[32], w[32];

    WbGet(b, sizeof(b), w, sizeof(w));
    PanelClearItems(p);
    ValueRow(p, MSG(265, "Title bar buttons"), WbButtonsLabel(b), "buttons");
    ValueRow(p, MSG(266, "Border width"),
             strcmp(w, "thin") == 0 ? MSG(267, "thin") :
             strcmp(w, "thick") == 0 ? MSG(268, "thick (easier to grab)") :
             MSG(269, "normal"), "border");
    PanelSetStatus(p, MSG(270, "Window frames (Settings > Window has focus "
                               "and placement):"));
}

static void
WbChangeCB(Widget wid, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p);
    char   b[32], w[32];

    if (row < 0)
        return;
    WbGet(b, sizeof(b), w, sizeof(w));
    if (strcmp(p->keys[row], "buttons") == 0)
        snprintf(b, sizeof(b), "%s",
                 strcmp(b, "all") == 0 ? "nominimize" :
                 strcmp(b, "nominimize") == 0 ? "nomaximize" :
                 strcmp(b, "nomaximize") == 0 ? "close" : "all");
    else
        snprintf(w, sizeof(w), "%s",
                 strcmp(w, "normal") == 0 ? "thick" :
                 strcmp(w, "thick") == 0 ? "thin" : "normal");
    WbApply(p, b, w);
    WbRefresh(p);
    Reselect(p, row);
}

static Panel *
WbMake(Widget shell)
{
    Panel *p = PanelCreate(shell, "bordersDialog",
                           MSG(271, "Settings - Window Borders"), NULL);

    p->refresh = WbRefresh;
    PanelButton(p, MSG(87, "Change"), WbChangeCB);
    XtAddCallback(p->list, XmNdefaultActionCallback, WbChangeCB, (XtPointer) p);
    return p;
}

void
popup_bordersBB(Widget shell)
{
    ShowPanel(&wbPanel, WbMake);
}

/* ------------------------------------------------------------------ */
/* Network page extras: VPN connections, airplane mode (nmcli)         */
/* ------------------------------------------------------------------ */

/* "NAME (on)" / "NAME (off)" rows: choosing one turns it the other way */
static void
NetVpnChosen(const char *choice, XtPointer data)
{
    char   name[256];
    size_t n;
    Boolean on;
    char  *argv[] = { "nmcli", "connection", NULL, "id", name, NULL };

    snprintf(name, sizeof(name), "%s", choice);
    n = strlen(name);
    on = n > 5 && strcmp(name + n - 5, " (on)") == 0;
    if (on)
        name[n - 5] = '\0';
    else if (n > 6 && strcmp(name + n - 6, " (off)") == 0)
        name[n - 6] = '\0';
    argv[2] = on ? "down" : "up";
    Run((Panel *) data, argv);
}

static void
NetVpnListDone(int rc, char *output, XtPointer data)
{
    char  *line, *text = output, **items = NULL, *f[4];
    int    n = 0, i;

    while ((line = NextLine(&text)) != NULL)
    {
        char row[300];

        /* NAME:TYPE:DEVICE (terse, ':' escaped) */
        if (SysCmdSplitTerse(line, f, 4) < 3)
            continue;
        if (!strstr(f[1], "vpn") && !strstr(f[1], "wireguard"))
            continue;
        snprintf(row, sizeof(row), "%s (%s)", f[0], f[2][0] ? "on" : "off");
        items = (char **) XtRealloc((char *) items, (n + 1) * sizeof(char *));
        items[n++] = XtNewString(row);
    }
    if (n)
        Choose(MSG(274, "VPN"), MSG(275, "VPN connections (choose one to "
               "turn it on or off; add them with Edit Connections...):"),
               items, n, NetVpnChosen, data);
    else
        ErrDialog(MSG(276, "No VPN connection is set up. Add one with "
                           "Edit Connections... (or import a WireGuard or "
                           "OpenVPN file with nmcli)."), style.shell);
    for (i = 0; i < n; i++)
        XtFree(items[i]);
    XtFree((char *) items);
}

static void
NetVpnCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    char *argv[] = { "nmcli", "-t", "-f", "NAME,TYPE,DEVICE", "connection",
                     "show", NULL };

    if (!SysCmdRun(argv, NULL, 20, NetVpnListDone, client_data))
        ErrDialog(MSG(151, "The program for this is not installed."),
                  style.shell);
}

static void
NetAirplaneDone(int rc, char *output, XtPointer data)
{
    /* "enabled:disabled" (Wi-Fi, mobile): any radio on -> all off,
     * all off -> on ("disabled" does not contain "enabled") */
    Boolean anyOn = output && strstr(output, "enabled") != NULL;
    char   *argv[] = { "nmcli", "radio", "all", NULL, NULL };

    argv[3] = anyOn ? "off" : "on";
    Run((Panel *) data, argv);
}

static void
NetAirplaneCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    char *argv[] = { "nmcli", "-t", "-f", "WIFI,WWAN", "radio", NULL };

    (void) SysCmdRun(argv, NULL, 20, NetAirplaneDone, client_data);
}
