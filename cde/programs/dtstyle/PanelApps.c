/*
 * PanelApps.c - "which application should this button open?" at the
 * first use of a Front Panel button.  Included by SysPanels.c (it uses
 * the Front Panel and chooser code there).
 *
 * The calendar, home folder, text editor and mail buttons, while other
 * applications of their kind are installed, first run
 * "dtstyle -panelask <button>", which asks which one the button opens
 * (CDE's own included) and remembers the answer: for a button Settings
 * > Front Panel can change, as that change (so Reset there asks again);
 * for the calendar, in ~/.dt/panel-apps.  "dtstyle -panelapps", run at
 * login by Xsession.d/0070.dtmodern before the Workspace Manager
 * starts, writes the buttons that ask to ~/.dt/types/clanker-apps.fp
 * and clanker-apps.dt.  (Applications to add to a drawer are
 * recommended by its Install Icon, dtappfind -pick -for BUTTON.)
 *
 * ~/.dt/panel-apps, one entry per line:
 *   asked<TAB>button<TAB>command   answered (command empty: CDE's own,
 *                                  or the choice is Settings')
 *   off                            no questions
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 */

#define PA_STATE_MAX	128

typedef struct {
    const char *control;	/* main panel button */
    const char *askCats;	/* ";Category;" of the applications asked */
    Boolean     modern;		/* no question with modern-apps on */
} PaMap;

static const PaMap paMap[] = {
    { "Date",       ";Calendar;",    False },
    { "Home",       ";FileManager;", True },
    { "TextEditor", ";TextEditor;",  True },
    { "Mail",       ";Email;",       False },
};
#define PA_NMAP ((int) XtNumber(paMap))

/* A main panel button as dtwm.fp defines it, whatever its type. */
typedef struct {
    char  name[64], label[128], push[128];
    char *text;			/* the whole CONTROL ... } block */
} PaBlock;

static PaBlock paBlocks[PA_NMAP];

typedef struct {
    char kind;			/* 'a'sked */
    char key[128];		/* button */
    char exec[1024];
} PaState;

static PaState paState[PA_STATE_MAX];
static int     paNState;
static Boolean paOff;

/* -panelask */
static char    paAskControl[64];
static char  **paAskArgs;
static int     paAskNArgs;
static char   *paAskItems[FP_APPS_MAX + 1];
static int     paAskApp[FP_APPS_MAX + 1];
static int     paAskN;

static void
PaStateFile(char *buf, size_t len)
{
    snprintf(buf, len, "%s/.dt/panel-apps", style.home);
}

static void
PaAppsFile(char *buf, size_t len, const char *ext)
{
    snprintf(buf, len, "%s/.dt/types/clanker-apps.%s", style.home, ext);
}

static void
PaReadState(void)
{
    char  path[1100], line[1300], *f[3];
    FILE *fp;

    paNState = 0;
    paOff = False;
    PaStateFile(path, sizeof(path));
    if ((fp = fopen(path, "r")) == NULL)
        return;
    while (fgets(line, sizeof(line), fp) && paNState < PA_STATE_MAX)
    {
        line[strcspn(line, "\r\n")] = '\0';
        if (strcmp(line, "off") == 0)
            paOff = True;
        else if (strncmp(line, "asked\t", 6) == 0 &&
                 FpFields(line + 6, f, 2))
        {
            paState[paNState].kind = 'a';
            snprintf(paState[paNState].key, 128, "%s", f[0]);
            snprintf(paState[paNState].exec, 1024, "%s", f[1]);
            paNState++;
        }
    }
    fclose(fp);
}

static Boolean
PaWriteState(void)
{
    char  path[1100], tmp[1120], dir[1100];
    FILE *fp;
    int   fd, i;

    snprintf(dir, sizeof(dir), "%s/.dt", style.home);
    (void) mkdir(dir, 0755);
    PaStateFile(path, sizeof(path));
    snprintf(tmp, sizeof(tmp), "%s.XXXXXX", path);
    if ((fd = mkstemp(tmp)) < 0)
        return False;
    if ((fp = fdopen(fd, "w")) == NULL)
    {
        close(fd);
        unlink(tmp);
        return False;
    }
    fprintf(fp, "# Front Panel buttons' applications (dtstyle, PanelApps.c)\n");
    if (paOff)
        fprintf(fp, "off\n");
    for (i = 0; i < paNState; i++)
        fprintf(fp, "asked\t%s\t%s\n", paState[i].key, paState[i].exec);
    fchmod(fd, 0644);
    if (fclose(fp) != 0 || rename(tmp, path) != 0)
    {
        unlink(tmp);
        return False;
    }
    return True;
}

static PaState *
PaStateFind(char kind, const char *key)
{
    int i;

    for (i = 0; i < paNState; i++)
        if (paState[i].kind == kind && strcmp(paState[i].key, key) == 0)
            return &paState[i];
    return NULL;
}

static void
PaStateSet(char kind, const char *key, const char *exec)
{
    PaState *s = PaStateFind(kind, key);

    if (!s)
    {
        if (paNState >= PA_STATE_MAX)
            return;
        s = &paState[paNState++];
        s->kind = kind;
        snprintf(s->key, sizeof(s->key), "%s", key);
    }
    snprintf(s->exec, sizeof(s->exec), "%s", exec ? exec : "");
}

static void
PaStateForget(char kind, const char *key)
{
    PaState *s = PaStateFind(kind, key);

    if (s)
        *s = paState[--paNState];
}

/* The main panel buttons of paMap, from the system dtwm.fp. */
static void
PaReadBlocks(void)
{
    FILE   *fp = FpOpenSystem();
    char    line[512], *t, *v, name[64] = "", container[64] = "";
    char   *text = NULL;
    size_t  tlen = 0;
    int     i, kind = 0;

    for (i = 0; i < PA_NMAP; i++)
    {
        XtFree(paBlocks[i].text);
        memset(&paBlocks[i], 0, sizeof(paBlocks[i]));
    }
    if (!fp)
        return;
    while (fgets(line, sizeof(line), fp))
    {
        if (kind == 'C')
        {
            size_t n = strlen(line);

            text = XtRealloc(text, tlen + n + 1);
            memcpy(text + tlen, line, n + 1);
            tlen += n;
        }
        t = FpTrim(line);
        if (strncmp(t, "CONTROL ", 8) == 0 || strncmp(t, "SUBPANEL ", 9) == 0)
        {
            kind = *t;
            snprintf(name, sizeof(name), "%s", FpTrim(strchr(t, ' ') + 1));
            container[0] = '\0';
            XtFree(text);
            text = NULL;
            tlen = 0;
            if (kind == 'C')
            {
                text = XtMalloc(strlen(name) + 10);
                sprintf(text, "CONTROL %s\n", name);
                tlen = strlen(text);
            }
            continue;
        }
        if (!kind)
            continue;
        if (*t == '}')
        {
            for (i = 0; i < PA_NMAP; i++)
                if (kind == 'C' && strcmp(name, paMap[i].control) == 0 &&
                         strcmp(container, "Top") == 0)
                {
                    snprintf(paBlocks[i].name, 64, "%s", name);
                    XtFree(paBlocks[i].text);
                    paBlocks[i].text = text;
                    text = NULL;
                }
            XtFree(text);
            text = NULL;
            tlen = 0;
            kind = 0;
            continue;
        }
        for (v = t; *v && *v != ' ' && *v != '\t'; v++)
            ;
        if (*v)
            *v++ = '\0';
        v = FpTrim(v);
        if (strcmp(t, "CONTAINER_NAME") == 0)
            snprintf(container, sizeof(container), "%s", v);
        for (i = 0; kind == 'C' && i < PA_NMAP; i++)
            if (strcmp(name, paMap[i].control) == 0)
            {
                if (strcmp(t, "LABEL") == 0)
                    snprintf(paBlocks[i].label, 128, "%s", v);
                else if (strcmp(t, "PUSH_ACTION") == 0)
                    snprintf(paBlocks[i].push, 128, "%s", v);
            }
    }
    XtFree(text);
    fclose(fp);
    for (i = 0; i < PA_NMAP; i++)
        if (!paBlocks[i].label[0])
            snprintf(paBlocks[i].label, 128, "%s", paMap[i].control);
}

static int
PaMapIndex(const char *control)
{
    int i;

    for (i = 0; i < PA_NMAP; i++)
        if (strcmp(paMap[i].control, control) == 0)
            return i;
    return -1;
}

/* Position of the first of "want"'s categories that "have" has
 * (0 = the button's main kind), or -1. */
static int
PaCatsRank(const char *have, const char *want)
{
    char tok[64];
    const char *p = want + 1, *e;
    int  r = 0;

    while ((e = strchr(p, ';')) != NULL)
    {
        if (e > p && (size_t) (e - p) + 3 <= sizeof(tok))
        {
            snprintf(tok, sizeof(tok), ";%.*s;", (int) (e - p), p);
            if (strstr(have, tok))
                return r;
        }
        r++;
        p = e + 1;
    }
    return -1;
}

/* Helpers that come with an application rather than being one to
 * open from a button: settings modules, theme editors, exporters,
 * servers. */
static Boolean
PaHelper(int i)
{
    static const char *const words[] = {
        "Theme Editor", "Exporter", "Importer", " Server", "Settings",
        "Wizard", "Preferences", NULL
    };
    int k;

    if (strstr(fpAppCats[i], ";Settings;") ||
        strstr(fpAppCats[i], ";DesktopSettings;"))
        return True;
    for (k = 0; words[k]; k++)
        if (strstr(fpAppName[i], words[k]))
            return True;
    return False;
}

static int paRank[FP_APPS_MAX];

static int
PaNameCmp(const void *a, const void *b)
{
    int ia = *(const int *) a, ib = *(const int *) b;

    if (paRank[ia] != paRank[ib])
        return paRank[ia] - paRank[ib];
    return strcasecmp(fpAppName[ia], fpAppName[ib]);
}

/* The applications a button can open, by name; indexes into fpApp*.
 * Needs FpReadApps. */
static int
PaCandidates(int m, int *out, int max)
{
    int i, n = 0, *all;

    all = (int *) XtMalloc((fpNApps + 1) * sizeof(int));
    for (i = 0; i < fpNApps; i++)
    {
        if (!fpAppPanelOk[i] || (paRank[i] = PaCatsRank(fpAppCats[i],
                                                        paMap[m].askCats)) < 0 ||
            PaHelper(i))
            continue;
        all[n++] = i;
    }
    qsort(all, n, sizeof(int), PaNameCmp);
    if (n > max)
        n = max;
    memcpy(out, all, n * sizeof(int));
    XtFree((char *) all);
    return n;
}

static Boolean
PaModernAppsOn(void)
{
    char path[1100];

    snprintf(path, sizeof(path), "%s/.dt/modern-apps", style.home);
    return access(path, F_OK) == 0;
}

/* The button's system definition with another push action (and without
 * PUSH_RECALL/CLIENT_NAME, which would wait for CDE's program). */
static void
PaWriteOverride(FILE *fp, PaBlock *b, const char *action)
{
    char *s = b->text, *e, *t;

    while (s && *s)
    {
        e = strchr(s, '\n');
        e = e ? e + 1 : s + strlen(s);
        for (t = s; *t == ' ' || *t == '\t'; t++)
            ;
        if (strncmp(t, "PUSH_ACTION", 11) == 0)
            fprintf(fp, "  PUSH_ACTION\t\t%s\n", action);
        else if (strncmp(t, "PUSH_RECALL", 11) != 0 &&
                 strncmp(t, "CLIENT_NAME", 11) != 0)
            fwrite(s, 1, e - s, fp);
        s = e;
    }
    fprintf(fp, "\n");
}

/* Whether a button asks which application it opens. */
static Boolean
PaAsks(int m)
{
    PaBlock *b = &paBlocks[m];
    int      cand[8];

    if (paOff || !b->text || !b->push[0] ||
        FpChoiceFor(paMap[m].control) || PaStateFind('a', paMap[m].control) ||
        (paMap[m].modern && PaModernAppsOn()))
        return False;
    return PaCandidates(m, cand, 8) > 0;
}

/*
 * Write ~/.dt/types/clanker-apps.fp and .dt (or remove them when there
 * is nothing to add).  False when they could not be written.
 */
/* Clanker: same contents?  Then the old file stays (and keeps its
 * time, so nothing downstream thinks the panel changed). */
static Boolean
PaSameFile(const char *a, const char *b)
{
    FILE  *fa, *fb;
    char   ba[4096], bb[4096];
    size_t na, nb;
    Boolean same = False;

    if ((fa = fopen(a, "r")) == NULL)
        return False;
    if ((fb = fopen(b, "r")) == NULL)
    {
        fclose(fa);
        return False;
    }
    for (;;)
    {
        na = fread(ba, 1, sizeof(ba), fa);
        nb = fread(bb, 1, sizeof(bb), fb);
        if (na != nb || memcmp(ba, bb, na) != 0)
            break;
        if (na == 0)
        {
            same = True;
            break;
        }
    }
    fclose(fa);
    fclose(fb);
    return same;
}

static Boolean
PanelAppsUpdate(void)
{
    char  fpPath[1100], dtPath[1100], tmp[1120], tmp2[1120], dir[1100],
          action[128], ctl[64];
    int   m, fd1, fd2, written = 0;
    FILE *fp, *dt;

    PaReadState();
    PaAppsFile(fpPath, sizeof(fpPath), "fp");
    PaAppsFile(dtPath, sizeof(dtPath), "dt");
    if (paOff)
    {
        /* switched off: nothing would be written (see !written below),
           so don't read every installed application first (Clanker) */
        unlink(fpPath);
        unlink(dtPath);
        return True;
    }
    FpReadControls();
    FpReadChoices();
    PaReadBlocks();
    FpReadApps();
    snprintf(dir, sizeof(dir), "%s/.dt", style.home);
    (void) mkdir(dir, 0755);
    snprintf(dir, sizeof(dir), "%s/.dt/types", style.home);
    (void) mkdir(dir, 0755);
    snprintf(tmp, sizeof(tmp), "%s.XXXXXX", fpPath);
    snprintf(tmp2, sizeof(tmp2), "%s.XXXXXX", dtPath);
    fd1 = mkstemp(tmp);
    fd2 = fd1 >= 0 ? mkstemp(tmp2) : -1;
    fp = fd1 >= 0 ? fdopen(fd1, "w") : NULL;
    dt = fd2 >= 0 ? fdopen(fd2, "w") : NULL;
    if (!fp || !dt)
    {
        if (fp) fclose(fp); else if (fd1 >= 0) close(fd1);
        if (dt) fclose(dt); else if (fd2 >= 0) close(fd2);
        if (fd1 >= 0) unlink(tmp);
        if (fd2 >= 0) unlink(tmp2);
        return False;
    }
    fprintf(fp, "# Front Panel buttons that ask which application they"
                " open, or open\n# the one chosen.  Written by dtstyle"
                " -panelapps; see ~/.dt/panel-apps.\n\n");
    fprintf(dt, "# Actions for clanker-apps.fp.  Written by dtstyle.\n\n");

    for (m = 0; m < PA_NMAP && !paOff; m++)
    {
        PaBlock *b = &paBlocks[m];
        PaState *s;

        if (!b->text)
            continue;
        snprintf(ctl, sizeof(ctl), "%s", paMap[m].control);

        /* the button */
        if (FpChoiceFor(ctl))
            continue;			/* Settings' choice */
        s = PaStateFind('a', ctl);
        if (s && s->exec[0])
        {
            fprintf(fp, "#@u %s\t%s\n", ctl, s->exec);
            snprintf(action, sizeof(action), "ClankerAppsUse%s", ctl);
            PaWriteOverride(fp, b, action);
            fprintf(dt, "ACTION ClankerAppsUse%s\n{\n  LABEL\t\t%s\n"
                        "  TYPE\t\tCOMMAND\n  WINDOW_TYPE\tNO_STDIO\n"
                        "  EXEC_STRING\t%s %%Args%%\n}\n\n",
                    ctl, b->label, s->exec);
            written++;
        }
        else if (PaAsks(m))
        {
            fprintf(fp, "#@a %s\n", ctl);
            snprintf(action, sizeof(action), "ClankerAsk%s", ctl);
            PaWriteOverride(fp, b, action);
            fprintf(dt, "ACTION ClankerAsk%s\n{\n  LABEL\t\t%s\n"
                        "  TYPE\t\tCOMMAND\n  WINDOW_TYPE\tNO_STDIO\n"
                        "  EXEC_STRING\t%s/bin/dtstyle -panelask %s"
                        " %%Args%%\n}\n\n",
                    ctl, b->label, CDE_INSTALLATION_TOP, ctl);
            written++;
        }
    }

    fchmod(fd1, 0644);
    fchmod(fd2, 0644);
    if (fclose(fp) != 0 || fclose(dt) != 0)
    {
        unlink(tmp);
        unlink(tmp2);
        return False;
    }
    if (!written)
    {
        unlink(tmp);
        unlink(tmp2);
        unlink(fpPath);
        unlink(dtPath);
        return True;
    }
    if (PaSameFile(tmp, fpPath) && PaSameFile(tmp2, dtPath))
    {
        unlink(tmp);
        unlink(tmp2);
        return True;
    }
    if (rename(tmp2, dtPath) != 0 || rename(tmp, fpPath) != 0)
    {
        unlink(tmp);
        unlink(tmp2);
        return False;
    }
    return True;
}

/* ---- "dtstyle -panelapps": at login, no window -------------------- */

int
PanelAppsAtLogin(void)
{
    return PanelAppsUpdate() ? 0 : 1;
}

/* ---- Settings > Front Panel --------------------------------------- */

/* Reset on a button: ask again at its next use. */
static Boolean
PaForget(const char *control)
{
    PaReadState();
    if (!PaStateFind('a', control))
        return False;
    PaStateForget('a', control);
    return PaWriteState();
}

/* ---- "dtstyle -panelask <button> [files]": the first use ----------- */

/* Start a command with the button's arguments (dropped files). */
static void
PaLaunch(const char *cmd)
{
    pid_t  pid;
    char **argv;
    char   script[1100];
    int    i;

    snprintf(script, sizeof(script), "exec %s \"$@\"", cmd);
    argv = (char **) XtMalloc((paAskNArgs + 5) * sizeof(char *));
    argv[0] = "/bin/sh";
    argv[1] = "-c";
    argv[2] = script;
    argv[3] = "sh";
    for (i = 0; i < paAskNArgs; i++)
        argv[4 + i] = paAskArgs[i];
    argv[4 + paAskNArgs] = NULL;
    if ((pid = fork()) == 0)
    {
        setsid();
        close(ConnectionNumber(style.display));
        execv(argv[0], argv);
        _exit(127);
    }
    XtFree((char *) argv);
}

static void
PaExitTO(XtPointer client_data, XtIntervalId *id)
{
    exit(0);
}

/* The dialog went away (OK, Cancel or closed): leave once the choice,
 * if any, is handled. */
static void
PaAskUnmapCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    XtAppAddTimeOut(XtWidgetToApplicationContext(style.shell), 0,
                    PaExitTO, NULL);
}

static void
PaAskChosen(const char *choice, XtPointer data)
{
    int        m = PaMapIndex(paAskControl), i, app = -1;
    PaBlock   *b;
    char       cmd[1100];

    if (m < 0)
        return;
    b = &paBlocks[m];
    for (i = 0; i < paAskN; i++)
        if (strcmp(choice, paAskItems[i]) == 0)
            break;
    if (i == paAskN)			/* typed: any part of a name */
    {
        for (i = 1; i < paAskN; i++)
            if (strcasestr(paAskItems[i], choice))
                break;
        if (i == paAskN)
            return;
    }
    app = paAskApp[i];

    PaReadState();
    if (app < 0)
    {
        /* CDE's own: as before, and no question again */
        PaStateSet('a', paAskControl, "");
        snprintf(cmd, sizeof(cmd), "%s/bin/dtaction %s",
                 CDE_INSTALLATION_TOP, b->push);
    }
    else if (FpControlNamed(paAskControl) && fpNChoices < FP_MAX)
    {
        /* as if chosen in Settings > Front Panel (Reset there undoes) */
        FpChoice *ch = &fpChoices[fpNChoices++];

        snprintf(ch->control, sizeof(ch->control), "%s", paAskControl);
        snprintf(ch->label, sizeof(ch->label), "%s", fpAppName[app]);
        snprintf(ch->exec, sizeof(ch->exec), "%s", fpAppExec[app]);
        if (!FpWriteChoices())
            fpNChoices--;
        PaStateSet('a', paAskControl, "");
        snprintf(cmd, sizeof(cmd), "%s", fpAppExec[app]);
    }
    else
    {
        PaStateSet('a', paAskControl, fpAppExec[app]);
        snprintf(cmd, sizeof(cmd), "%s", fpAppExec[app]);
    }
    (void) PaWriteState();
    (void) PanelAppsUpdate();
    _DtWmRestartNoConfirm(style.display,
                          RootWindow(style.display, style.screenNum));
    PaLaunch(cmd);
}

/*
 * After the toolkit is up: ask, start the chosen application, leave.
 * Returns only when there is nothing to ask (then the caller runs
 * CDE's own program).
 */
int
PanelAsk(const char *control, char **args, int nargs)
{
    int  m = PaMapIndex(control), cand[FP_APPS_MAX], n, i;
    char prompt[600], own[300];
    Arg  a[3];

    snprintf(paAskControl, sizeof(paAskControl), "%s", control);
    paAskArgs = args;
    paAskNArgs = nargs;
    if (m < 0)
        return 1;
    PaReadState();
    FpReadControls();
    FpReadChoices();
    PaReadBlocks();
    FpReadApps();
    if (!paBlocks[m].push[0])
        return 1;
    n = PaCandidates(m, cand, FP_APPS_MAX);

    snprintf(own, sizeof(own), "%s %s", paBlocks[m].label,
             MSG(324, "(CDE's own)"));
    paAskItems[0] = own;
    paAskApp[0] = -1;
    for (i = 0; i < n; i++)
    {
        paAskItems[i + 1] = fpAppName[cand[i]];
        paAskApp[i + 1] = cand[i];
    }
    paAskN = n + 1;
    if (n == 0)
    {
        /* nothing else installed (any more): CDE's own, unasked */
        snprintf(prompt, sizeof(prompt), "%s/bin/dtaction %s",
                 CDE_INSTALLATION_TOP, paBlocks[m].push);
        style.display = XtDisplay(style.shell);
        PaLaunch(prompt);
        return 0;
    }

    XtSetArg(a[0], XmNwidth, 1);
    XtSetArg(a[1], XmNheight, 1);
    XtSetArg(a[2], XmNmappedWhenManaged, False);
    XtSetValues(style.shell, a, 3);
    XtRealizeWidget(style.shell);

    snprintf(prompt, sizeof(prompt), MSG(325,
        "Which application should the %s button open?\n"
        "Settings > Front Panel changes it later."), paBlocks[m].label);
    Choose(MSG(326, "Choose an Application"), prompt, paAskItems, paAskN,
           PaAskChosen, NULL);
    XtAddCallback(chooseDialog, XmNunmapCallback, PaAskUnmapCB, NULL);
    XtAppMainLoop(XtWidgetToApplicationContext(style.shell));
    return 0;
}
