/*
 * SysPanels.c - Style Manager panels for Network, Bluetooth and
 * software Updates.
 *
 * The panels drive the system's own tools, so they need no new
 * libraries and keep working as those tools evolve:
 *
 *   Network    NetworkManager's nmcli
 *   Bluetooth  BlueZ's bluetoothctl
 *   Updates    PackageKit (pkcon), apt, dnf, zypper, pacman, Gentoo's
 *              emerge, or the BSD package tools; installing runs in a
 *              terminal so sudo, doas or su can ask for the password
 *              there; with topgrade installed, also "Update Everything";
 *              and the desktop itself from its source code (dtupdate)
 *
 * When a tool is missing the panel says so and stays harmless; the
 * buttons only appear in the Style Manager main window when the tool
 * is there (MainWin.c).  Commands run in the background (SysCmd.c) and
 * the Wi-Fi password never appears on a command line.
 *
 * The layout follows other desktops' settings panels (a status line
 * with an on/off switch, a list, actions underneath); no code was
 * copied from them.
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <stdint.h>
#include <ctype.h>
#include <errno.h>

#include <X11/XKBlib.h>
#include <X11/keysym.h>
#include <X11/Xutil.h>
#include <Xm/Xm.h>
#include <Xm/Form.h>
#include <Xm/LabelG.h>
#include <Xm/List.h>
#include <Xm/PushBG.h>
#include <Xm/RowColumn.h>
#include <Xm/ToggleBG.h>
#include <Xm/SelectioB.h>
#include <Xm/TextF.h>
#include <Xm/MessageB.h>

#include <Dt/DialogBox.h>
#include <Dt/HourGlass.h>
#include <Dt/DtP.h>
#include <Dt/Wsm.h>
#include <Dt/WsmP.h>

#include "Main.h"
#include "Help.h"
#include "SysCmd.h"
#include "SysPanels.h"
#include "Access.h"
#include "ExtTheme.h"
#include "ColorMain.h"
#include "Laptop.h"

#define MSG(n, s) ((char *)GETMESSAGE(20, n, s))

#define MAX_BUTTONS 8

typedef struct _Panel Panel;
typedef void (*PanelProc)(Panel *p);

struct _Panel {
    Widget     dialog;
    Widget     status;
    Widget     toggle;
    Widget     list;
    Widget     rc;
    Widget     button[MAX_BUTTONS];
    int        nButtons;
    char     **keys;		/* per list row: SSID, address, ... */
    char     **extra;		/* per list row: security, ... */
    int        nItems;
    PanelProc  refresh;
    Boolean    mapped;
};

/* ------------------------------------------------------------------ */
/* Generic panel                                                      */
/* ------------------------------------------------------------------ */

static void
PanelSetStatus(Panel *p, const char *text)
{
    XmString s = CMPSTR((char *) text);

    XtVaSetValues(p->status, XmNlabelString, s, NULL);
    XmStringFree(s);
}

static void
PanelBusy(Panel *p, Boolean busy)
{
    int i;

    for (i = 0; i < p->nButtons; i++)
        XtSetSensitive(p->button[i], !busy);
    if (p->toggle)
        XtSetSensitive(p->toggle, !busy);
    if (busy)
        PanelSetStatus(p, MSG(1, "Working..."));
}

static void
PanelClearItems(Panel *p)
{
    int i;

    for (i = 0; i < p->nItems; i++)
    {
        XtFree(p->keys[i]);
        XtFree(p->extra[i]);
    }
    XtFree((char *) p->keys);
    XtFree((char *) p->extra);
    p->keys = p->extra = NULL;
    p->nItems = 0;
    XmListDeleteAllItems(p->list);
}

static void
PanelAddItem(Panel *p, const char *label, const char *key, const char *extra)
{
    XmString s;

    p->keys = (char **) XtRealloc((char *) p->keys,
                                  (p->nItems + 1) * sizeof(char *));
    p->extra = (char **) XtRealloc((char *) p->extra,
                                   (p->nItems + 1) * sizeof(char *));
    p->keys[p->nItems] = XtNewString(key ? key : "");
    p->extra[p->nItems] = XtNewString(extra ? extra : "");
    p->nItems++;
    s = CMPSTR((char *) label);
    XmListAddItemUnselected(p->list, s, 0);
    XmStringFree(s);
}

/* Separator rows: a line between groups of rows, like the etched
 * lines between groups in menus.  A list cannot draw one, so the row is
 * a line of spaces struck through in the shadow color (dashes with
 * Motif before 2.2), as wide as
 * the widest row; it cannot be chosen.  PanelSeparatorsDone() sizes
 * them once all rows are in. */
#define PANEL_SEPARATOR_KEY "\001separator"

static Boolean
PanelIsSeparator(Panel *p, int row)
{
    return row >= 0 && row < p->nItems &&
           strcmp(p->keys[row], PANEL_SEPARATOR_KEY) == 0;
}

static void
PanelAddSeparator(Panel *p)
{
    PanelAddItem(p, "", PANEL_SEPARATOR_KEY, "");
}

#ifdef XmNstrikethruType
/* A rendition that strikes through text in the list's shadow color:
 * a line of spaces drawn with it is a separator line. */
#define PANEL_SEPARATOR_TAG "panelSeparator"
static Boolean
PanelSeparatorRendition(Panel *p)
{
    XmRenderTable rt = NULL, nrt;
    XmRendition   r, base;
    XmStringTag  *tags = NULL;
    Pixel         shadow;
    XtPointer     font = NULL;
    XmFontType    type = XmFONT_IS_FONT;
    Arg           args[6];
    int           n, nt, i;

    XtVaGetValues(p->list, XmNrenderTable, &rt,
                  XmNbottomShadowColor, &shadow, NULL);
    if (!rt)
        return False;
    if ((r = XmRenderTableGetRendition(rt, PANEL_SEPARATOR_TAG)) != NULL)
    {
        XmRenditionFree(r);
        return True;
    }
    nt = XmRenderTableGetTags(rt, &tags);
    if (nt <= 0)
        return False;
    base = XmRenderTableGetRendition(rt, tags[0]);
    for (i = 0; i < nt; i++)
        XtFree(tags[i]);
    XtFree((char *) tags);
    if (!base)
        return False;
    n = 0;
    XtSetArg(args[n], XmNfont, &font); n++;
    XtSetArg(args[n], XmNfontType, &type); n++;
    XmRenditionRetrieve(base, args, n);
    n = 0;
    XtSetArg(args[n], XmNfont, font); n++;
    XtSetArg(args[n], XmNfontType, type); n++;
    XtSetArg(args[n], XmNloadModel, XmLOAD_IMMEDIATE); n++;
    XtSetArg(args[n], XmNstrikethruType, XmSINGLE_LINE); n++;
    XtSetArg(args[n], XmNrenditionForeground, shadow); n++;
    r = XmRenditionCreate(p->list, PANEL_SEPARATOR_TAG, args, n);
    XmRenditionFree(base);
    if (!r)
        return False;
    nrt = XmRenderTableAddRenditions(XmRenderTableCopy(rt, NULL, 0), &r, 1,
                                     XmMERGE_REPLACE);
    XmRenditionFree(r);
    XtVaSetValues(p->list, XmNrenderTable, nrt, NULL);
    XmRenderTableFree(nrt);
    return True;
}
#endif

static void
PanelSeparatorsDone(Panel *p)
{
    XmString     *items = NULL;
    int           n = 0, i, w = 0, unit, count;
    char         *buf;
    XmString      s;
    XmRenderTable rt = NULL;
    Boolean       ruled = False;

    for (i = 0; i < p->nItems; i++)
        if (PanelIsSeparator(p, i))
            break;
    if (i == p->nItems)
        return;
#ifdef XmNstrikethruType
    ruled = PanelSeparatorRendition(p);
#endif
    XtVaGetValues(p->list, XmNitems, &items, XmNitemCount, &n,
                  XmNrenderTable, &rt, NULL);
    if (n != p->nItems || !rt)
        return;
    for (i = 0; i < n; i++)
        if (!PanelIsSeparator(p, i))
        {
            Dimension iw = XmStringWidth(rt, items[i]);
            if ((int) iw > w)
                w = iw;
        }
    s = CMPSTR(ruled ? " " : "-");
    unit = XmStringWidth(rt, s);
    XmStringFree(s);
    if (unit <= 0)
        return;
    count = w / unit;
    if (count < 8)
        count = 8;
    buf = XtMalloc(count + 1);
    memset(buf, ruled ? ' ' : '-', count);
    buf[count] = '\0';
#ifdef XmNstrikethruType
    if (ruled)
        s = XmStringGenerate(buf, NULL, XmCHARSET_TEXT, PANEL_SEPARATOR_TAG);
    else
#endif
        s = CMPSTR(buf);
    XtFree(buf);
    for (i = 0; i < p->nItems; i++)
        if (PanelIsSeparator(p, i))
            XmListReplaceItemsPos(p->list, &s, 1, i + 1);
    XmStringFree(s);
}

/* A separator row cannot stay selected. */
static void
PanelSeparatorCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    XmListCallbackStruct *cb = (XmListCallbackStruct *) call_data;

    if (cb && PanelIsSeparator(p, cb->item_position - 1))
        XmListDeselectPos(w, cb->item_position);
}

/* Selected row, or -1 (also for a separator). */
static int
PanelSelected(Panel *p)
{
    int *pos = NULL, count = 0, row = -1;

    if (XmListGetSelectedPos(p->list, &pos, &count) && count > 0)
        row = pos[0] - 1;
    XtFree((char *) pos);
    if (PanelIsSeparator(p, row))
        return -1;
    return (row >= 0 && row < p->nItems) ? row : -1;
}

static void
PanelCloseCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    XtUnmanageChild(w);
}

static void
PanelMapCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;

    if (!p->mapped)
    {
        DtWsmRemoveWorkspaceFunctions(style.display, XtWindow(XtParent(w)));
        putDialog(style.shell, w);
        p->mapped = True;
    }
    if (p->refresh)
        (*p->refresh)(p);
}

static Widget
PanelButton(Panel *p, char *label, XtCallbackProc cb)
{
    XmString s = CMPSTR(label);
    Widget   b;

    b = XtVaCreateManagedWidget("button", xmPushButtonGadgetClass, p->rc,
                                XmNlabelString, s, NULL);
    XmStringFree(s);
    XtAddCallback(b, XmNactivateCallback, cb, (XtPointer) p);
    if (p->nButtons < MAX_BUTTONS)
        p->button[p->nButtons++] = b;
    return b;
}

/*
 * A dialog with a status line (and optional on/off toggle) on top, a
 * list in the middle and a row of buttons at the bottom.
 */
static Panel *
PanelCreate(Widget parent, char *name, char *title, char *toggleLabel)
{
    Panel   *p = (Panel *) XtCalloc(1, sizeof(Panel));
    Widget   form;
    XmString strings[1], s;
    Arg      args[10];
    int      n;

    strings[0] = CMPSTR((char *) _DtCloseString);
    n = 0;
    XtSetArg(args[n], XmNbuttonCount, 1); n++;
    XtSetArg(args[n], XmNbuttonLabelStrings, strings); n++;
    XtSetArg(args[n], XmNdefaultPosition, False); n++;
    p->dialog = __DtCreateDialogBoxDialog(parent, name, args, n);
    XmStringFree(strings[0]);
    XtVaSetValues(XtParent(p->dialog), XmNtitle, title,
                  XmNuseAsyncGeometry, True, NULL);
    XtAddCallback(p->dialog, XmNcallback, PanelCloseCB, NULL);
    XtAddCallback(p->dialog, XmNmapCallback, PanelMapCB, (XtPointer) p);
    XtAddCallback(p->dialog, XmNhelpCallback,
                  (XtCallbackProc) HelpRequestCB,
                  (XtPointer) HELP_MAIN_WINDOW);

    form = XtVaCreateWidget("form", xmFormWidgetClass, p->dialog,
                            XmNchildType, XmWORK_AREA,
                            XmNhorizontalSpacing, style.horizontalSpacing,
                            XmNverticalSpacing, style.verticalSpacing,
                            NULL);

    if (toggleLabel)
    {
        s = CMPSTR(toggleLabel);
        p->toggle = XtVaCreateManagedWidget("toggle",
                        xmToggleButtonGadgetClass, form,
                        XmNlabelString, s,
#ifdef XmINDICATOR_CHECK_BOX
                        XmNindicatorOn, XmINDICATOR_CHECK_BOX,
#endif
                        XmNtopAttachment, XmATTACH_FORM,
                        XmNrightAttachment, XmATTACH_FORM, NULL);
        XmStringFree(s);
    }

    s = CMPSTR(" ");
    p->status = XtVaCreateManagedWidget("status", xmLabelGadgetClass, form,
                        XmNlabelString, s,
                        XmNalignment, XmALIGNMENT_BEGINNING,
                        XmNtopAttachment, XmATTACH_FORM,
                        XmNleftAttachment, XmATTACH_FORM,
                        XmNrightAttachment,
                            p->toggle ? XmATTACH_WIDGET : XmATTACH_FORM,
                        XmNrightWidget, p->toggle, NULL);
    XmStringFree(s);

    p->rc = XtVaCreateManagedWidget("buttons", xmRowColumnWidgetClass, form,
                        XmNorientation, XmHORIZONTAL,
                        XmNpacking, XmPACK_TIGHT,
                        XmNbottomAttachment, XmATTACH_FORM,
                        XmNleftAttachment, XmATTACH_FORM,
                        XmNrightAttachment, XmATTACH_FORM, NULL);

    n = 0;
    XtSetArg(args[n], XmNvisibleItemCount, 10); n++;
    XtSetArg(args[n], XmNselectionPolicy, XmBROWSE_SELECT); n++;
    XtSetArg(args[n], XmNwidth, 420); n++;
    p->list = XmCreateScrolledList(form, "list", args, n);
    XtVaSetValues(XtParent(p->list),
                  XmNtopAttachment, XmATTACH_WIDGET,
                  XmNtopWidget, p->status,
                  XmNleftAttachment, XmATTACH_FORM,
                  XmNrightAttachment, XmATTACH_FORM,
                  XmNbottomAttachment, XmATTACH_WIDGET,
                  XmNbottomWidget, p->rc, NULL);
    /* Registered first, so a panel's own callbacks see no selection
     * when a separator row was clicked. */
    XtAddCallback(p->list, XmNbrowseSelectionCallback, PanelSeparatorCB,
                  (XtPointer) p);
    XtAddCallback(p->list, XmNdefaultActionCallback, PanelSeparatorCB,
                  (XtPointer) p);
    XtManageChild(p->list);
    XtManageChild(form);
    return p;
}

/* Show a command's failure output. */
static void
PanelShowFailure(Panel *p, const char *what, char *output)
{
    char *msg;
    size_t len;

    len = strlen(what) + (output ? strlen(output) : 0) + 4;
    if (len > 2000)
        len = 2000;
    msg = XtMalloc(len + 1);
    sprintf(msg, "%.200s\n\n%.1790s", what, output ? output : "");
    ErrDialog(msg, style.shell);
    XtFree(msg);
}

/* Next line of 'text' (modified in place), or NULL. */
static char *
NextLine(char **text)
{
    char *line = *text, *nl;

    if (!line || !*line)
        return NULL;
    if ((nl = strchr(line, '\n')) != NULL)
    {
        *nl = '\0';
        *text = nl + 1;
    }
    else
        *text = line + strlen(line);
    return line;
}

/* ------------------------------------------------------------------ */
/* Masked password prompt                                             */
/* ------------------------------------------------------------------ */

typedef void (*PasswordProc)(const char *password, XtPointer data);

static Widget       pwDialog = NULL;
static char         pwBuf[256];
static int          pwLen = 0;
static PasswordProc pwProc;
static XtPointer    pwData;

/* Keep the real text in pwBuf; the field only shows '*'. */
static void
PasswordVerifyCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    XmTextVerifyCallbackStruct *cb = (XmTextVerifyCallbackStruct *) call_data;
    int start = (int) cb->startPos, end = (int) cb->endPos, add, i;

    if (start < 0) start = 0;
    if (end > pwLen) end = pwLen;
    if (start > end) start = end;
    add = cb->text ? cb->text->length : 0;
    if (pwLen - (end - start) + add >= (int) sizeof(pwBuf))
    {
        cb->doit = False;
        return;
    }
    memmove(pwBuf + start + add, pwBuf + end, pwLen - end);
    if (add > 0)
    {
        memcpy(pwBuf + start, cb->text->ptr, add);
        for (i = 0; i < add; i++)
            cb->text->ptr[i] = '*';
    }
    pwLen += add - (end - start);
    pwBuf[pwLen] = '\0';
}

static void
PasswordDoneCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    XmSelectionBoxCallbackStruct *cb =
        (XmSelectionBoxCallbackStruct *) call_data;
    Widget text = XmSelectionBoxGetChild(pwDialog, XmDIALOG_TEXT);

    XtUnmanageChild(pwDialog);
    if (cb->reason == XmCR_OK && pwProc)
        (*pwProc)(pwBuf, pwData);
    memset(pwBuf, 0, sizeof(pwBuf));
    pwLen = 0;
    XmTextFieldSetString(text, "");
    pwLen = 0;
    memset(pwBuf, 0, sizeof(pwBuf));
}

static void
AskPassword(char *prompt, PasswordProc proc, XtPointer data)
{
    XmString s;
    Widget   text;

    if (!pwDialog)
    {
        pwDialog = XmCreatePromptDialog(style.shell, "passwordDialog",
                                        NULL, 0);
        XtVaSetValues(XtParent(pwDialog), XmNtitle,
                      MSG(2, "Settings - Password"), NULL);
        text = XmSelectionBoxGetChild(pwDialog, XmDIALOG_TEXT);
        XtAddCallback(text, XmNmodifyVerifyCallback, PasswordVerifyCB, NULL);
        XtAddCallback(pwDialog, XmNokCallback, PasswordDoneCB, NULL);
        XtAddCallback(pwDialog, XmNcancelCallback, PasswordDoneCB, NULL);
        XtUnmanageChild(XmSelectionBoxGetChild(pwDialog,
                                               XmDIALOG_HELP_BUTTON));
    }
    pwProc = proc;
    pwData = data;
    s = CMPSTR(prompt);
    XtVaSetValues(pwDialog, XmNselectionLabelString, s, NULL);
    XmStringFree(s);
    XtManageChild(pwDialog);
}

/* ------------------------------------------------------------------ */
/* Network (NetworkManager / nmcli)                                   */
/* ------------------------------------------------------------------ */

static Panel *net = NULL;
static char   netStatus[600];
static char   netSsid[256];
static char   netSecurity[64];
static char   netPwFile[512];

static void NetRefresh(Panel *p);

static void
NetListDone(int rc, char *out, XtPointer data)
{
    Panel *p = (Panel *) data;
    char  *line, *f[4], label[400];
    char  *ssid[64], *sec[64];
    int    sig[64], use[64];
    int    i, n, k = 0, s;

    /* IN-USE:SIGNAL:SECURITY:SSID, one line per access point: merge
     * them per network, keeping "in use" and the strongest signal. */
    while (k < 64 && (line = NextLine(&out)) != NULL)
    {
        n = SysCmdSplitTerse(line, f, 4);
        if (n < 4 || !*f[3])
            continue;
        s = atoi(f[1]);
        for (i = 0; i < k && strcmp(ssid[i], f[3]) != 0; i++)
            ;
        if (i == k)
        {
            ssid[k] = f[3]; sec[k] = f[2]; sig[k] = s; use[k] = 0;
            k++;
        }
        if (*f[0] == '*')
            use[i] = 1;
        if (s > sig[i])
            sig[i] = s;
    }

    PanelClearItems(p);
    for (i = 0; i < k; i++)
    {
        Boolean secured = (*sec[i] && strcmp(sec[i], "--") != 0);

        sprintf(label, "%s %3d%%  %.200s%s%.60s%s", use[i] ? "*" : " ",
                sig[i], ssid[i], secured ? "   (" : "",
                secured ? sec[i] : "", secured ? ")" : "");
        PanelAddItem(p, label, ssid[i], sec[i]);
    }
    PanelBusy(p, False);
    if (p->nItems == 0)
    {
        sprintf(label, "%.250s %.100s", netStatus,
                MSG(10, "No Wi-Fi networks found."));
        PanelSetStatus(p, label);
    }
    else
        PanelSetStatus(p, netStatus);
}

static void
NetRadioDone(int rc, char *out, XtPointer data)
{
    Panel *p = (Panel *) data;
    Boolean on = (rc == 0 && strncmp(out, "enabled", 7) == 0);
    static char *list[] = { "nmcli", "-t", "-f",
        "IN-USE,SIGNAL,SECURITY,SSID", "device", "wifi", "list",
        "--rescan", "no", NULL };

    XmToggleButtonGadgetSetState(p->toggle, on, False);
    if (on && SysCmdRun(list, NULL, 30, NetListDone, (XtPointer) p))
        return;
    PanelClearItems(p);
    PanelBusy(p, False);
    PanelSetStatus(p, netStatus);
}

static void
NetActiveDone(int rc, char *out, XtPointer data)
{
    Panel *p = (Panel *) data;
    char  *line, *f[3];
    static char *radio[] = { "nmcli", "radio", "wifi", NULL };

    if (rc != 0)
    {
        PanelClearItems(p);
        PanelBusy(p, False);
        PanelSetStatus(p, MSG(11, "NetworkManager is not running."));
        return;
    }
    netStatus[0] = '\0';
    while ((line = NextLine(&out)) != NULL)
    {
        /* NAME:TYPE:DEVICE */
        if (SysCmdSplitTerse(line, f, 3) < 3 || strcmp(f[1], "loopback") == 0)
            continue;
        {
            const char *sep = netStatus[0] ? ", " : MSG(12, "Connected: ");

            /* sep, NAME, " (", DEVICE, ")" and the NUL */
            if (strlen(netStatus) + strlen(sep) + strlen(f[0]) +
                strlen(f[2]) + 4 > sizeof(netStatus))
                break;
            strcat(netStatus, sep);
        }
        strcat(netStatus, f[0]);
        strcat(netStatus, " (");
        strcat(netStatus, f[2]);
        strcat(netStatus, ")");
    }
    if (!netStatus[0])
        strcpy(netStatus, MSG(13, "Not connected."));
    if (!SysCmdRun(radio, NULL, 15, NetRadioDone, (XtPointer) p))
    {
        PanelBusy(p, False);
        PanelSetStatus(p, netStatus);
    }
}

static void
NetRefresh(Panel *p)
{
    static char *active[] = { "nmcli", "-t", "-f", "NAME,TYPE,DEVICE",
                              "connection", "show", "--active", NULL };

    if (!SysCmdHave("nmcli"))
    {
        PanelBusy(p, True);
        PanelSetStatus(p, MSG(14,
            "Network settings need NetworkManager (nmcli)."));
        return;
    }
    PanelBusy(p, True);
    if (!SysCmdRun(active, NULL, 20, NetActiveDone, (XtPointer) p))
        PanelBusy(p, False);
}

static void
NetActionDone(int rc, char *out, XtPointer data)
{
    Panel *p = (Panel *) data;

    if (netPwFile[0])
    {
        unlink(netPwFile);
        netPwFile[0] = '\0';
    }
    PanelBusy(p, False);
    if (rc != 0)
        PanelShowFailure(p, MSG(15, "The network command failed:"), out);
    NetRefresh(p);
}

static void
NetRun(Panel *p, char **argv)
{
    PanelBusy(p, True);
    if (!SysCmdRun(argv, NULL, 60, NetActionDone, (XtPointer) p))
        NetActionDone(-1, "", (XtPointer) p);
}

/* New WPA network: create the profile, then bring it up with the
 * password from a private file (never on a command line). */
static void
NetAddDone(int rc, char *out, XtPointer data)
{
    Panel *p = (Panel *) data;
    char  *up[8];

    if (rc != 0)
    {
        NetActionDone(rc, out, data);
        return;
    }
    up[0] = "nmcli"; up[1] = "connection"; up[2] = "up"; up[3] = "id";
    up[4] = netSsid; up[5] = "passwd-file"; up[6] = netPwFile; up[7] = NULL;
    if (!SysCmdRun(up, NULL, 90, NetActionDone, (XtPointer) p))
        NetActionDone(-1, "", data);
}

static void
NetPasswordGiven(const char *password, XtPointer data)
{
    Panel *p = (Panel *) data;
    char  *dir = getenv("XDG_RUNTIME_DIR");
    char  *add[14];
    FILE  *fp;
    int    fd;

    if (!dir || !*dir || strlen(dir) > 400)
        dir = "/tmp";
    sprintf(netPwFile, "%s/dtstyle-wifi.XXXXXX", dir);
    if ((fd = mkstemp(netPwFile)) < 0 || (fp = fdopen(fd, "w")) == NULL)
    {
        if (fd >= 0) close(fd);
        netPwFile[0] = '\0';
        return;
    }
    fprintf(fp, "802-11-wireless-security.psk:%s\n", password);
    fclose(fp);

    add[0] = "nmcli"; add[1] = "connection"; add[2] = "add";
    add[3] = "type"; add[4] = "wifi"; add[5] = "con-name"; add[6] = netSsid;
    add[7] = "ifname"; add[8] = "*"; add[9] = "ssid"; add[10] = netSsid;
    add[11] = "wifi-sec.key-mgmt";
    add[12] = strstr(netSecurity, "WPA3") && !strstr(netSecurity, "WPA2")
              ? "sae" : "wpa-psk";
    add[13] = NULL;
    PanelBusy(p, True);
    if (!SysCmdRun(add, NULL, 30, NetAddDone, (XtPointer) p))
        NetActionDone(-1, "", (XtPointer) p);
}

static void
NetKnownDone(int rc, char *out, XtPointer data)
{
    Panel *p = (Panel *) data;
    char  *line, *f[2], *argv[8];
    Boolean known = False;
    char   prompt[400];

    while (rc == 0 && (line = NextLine(&out)) != NULL)
        if (SysCmdSplitTerse(line, f, 2) == 2 &&
            strcmp(f[0], netSsid) == 0 && strstr(f[1], "wireless"))
            known = True;
    PanelBusy(p, False);

    if (known)
    {
        argv[0] = "nmcli"; argv[1] = "connection"; argv[2] = "up";
        argv[3] = "id"; argv[4] = netSsid; argv[5] = NULL;
        NetRun(p, argv);
    }
    else if (!netSecurity[0] || strcmp(netSecurity, "--") == 0)
    {
        argv[0] = "nmcli"; argv[1] = "device"; argv[2] = "wifi";
        argv[3] = "connect"; argv[4] = netSsid; argv[5] = NULL;
        NetRun(p, argv);
    }
    else if (strstr(netSecurity, "802.1X") || strstr(netSecurity, "WEP"))
        ErrDialog(MSG(16, "This network needs settings this panel does not\n"
                          "offer. Use Edit Connections."), style.shell);
    else
    {
        sprintf(prompt, "%.200s \"%.100s\":",
                MSG(17, "Password for"), netSsid);
        AskPassword(prompt, NetPasswordGiven, (XtPointer) p);
    }
}

static void
NetConnectCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p);
    static char *known[] = { "nmcli", "-t", "-f", "NAME,TYPE",
                             "connection", "show", NULL };

    if (row < 0)
        return;
    sprintf(netSsid, "%.250s", p->keys[row]);
    sprintf(netSecurity, "%.60s", p->extra[row]);
    PanelBusy(p, True);
    if (!SysCmdRun(known, NULL, 20, NetKnownDone, (XtPointer) p))
        PanelBusy(p, False);
}

static void
NetDisconnectDone(int rc, char *out, XtPointer data)
{
    Panel *p = (Panel *) data;
    char  *line, *f[3], dev[128], *argv[5];

    dev[0] = '\0';
    while (rc == 0 && (line = NextLine(&out)) != NULL)
        if (SysCmdSplitTerse(line, f, 3) == 3 &&
            strcmp(f[1], "wifi") == 0 && strcmp(f[2], "connected") == 0)
            sprintf(dev, "%.120s", f[0]);
    PanelBusy(p, False);
    if (!dev[0])
        return;
    argv[0] = "nmcli"; argv[1] = "device"; argv[2] = "disconnect";
    argv[3] = dev; argv[4] = NULL;
    NetRun(p, argv);
}

static void
NetDisconnectCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    static char *devs[] = { "nmcli", "-t", "-f", "DEVICE,TYPE,STATE",
                            "device", NULL };

    PanelBusy(p, True);
    if (!SysCmdRun(devs, NULL, 20, NetDisconnectDone, (XtPointer) p))
        PanelBusy(p, False);
}

static void
NetRescanDone(int rc, char *out, XtPointer data)
{
    NetRefresh((Panel *) data);
}

static void
NetRescanCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    static char *rescan[] = { "nmcli", "device", "wifi", "rescan", NULL };

    PanelBusy(p, True);
    if (!SysCmdRun(rescan, NULL, 30, NetRescanDone, (XtPointer) p))
        NetRefresh(p);
}

static void
NetEditCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    if (fork() == 0)
    {
        setsid();
        execlp("nm-connection-editor", "nm-connection-editor", (char *) NULL);
        _exit(127);
    }
}

static void
NetToggleCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    XmToggleButtonCallbackStruct *cb =
        (XmToggleButtonCallbackStruct *) call_data;
    char *argv[5];

    argv[0] = "nmcli"; argv[1] = "radio"; argv[2] = "wifi";
    argv[3] = cb->set ? "on" : "off"; argv[4] = NULL;
    NetRun(p, argv);
}

/* SysPanelsMore.c */
static const char *PasswordsLabel(void);
static void PasswordsChoose(void);
static const char *BrandingLabel(void);
static void BrandingChoose(void);
static const char *LogoLabel(void);
static void LogoChoose(void);
static const char *PictureLabel(void);
static void PictureChoose(void);
/* PanelApps.c */
static Boolean PaForget(const char *control);
static Boolean PanelAppsUpdate(void);
static void NetVpnCB(Widget w, XtPointer client_data, XtPointer call_data);
static void NetAirplaneCB(Widget w, XtPointer client_data, XtPointer call_data);

void
popup_networkBB(Widget shell)
{
    if (!net)
    {
        _DtTurnOnHourGlass(shell);
        net = PanelCreate(shell, "networkDialog",
                          MSG(3, "Settings - Network"), MSG(4, "Wi-Fi"));
        net->refresh = NetRefresh;
        XtAddCallback(net->toggle, XmNvalueChangedCallback, NetToggleCB,
                      (XtPointer) net);
        PanelButton(net, MSG(5, "Connect"), NetConnectCB);
        PanelButton(net, MSG(6, "Disconnect"), NetDisconnectCB);
        PanelButton(net, MSG(7, "Rescan"), NetRescanCB);
        PanelButton(net, MSG(272, "VPN..."), NetVpnCB);
        PanelButton(net, MSG(273, "Airplane Mode"), NetAirplaneCB);
        if (SysCmdHave("nm-connection-editor"))
            PanelButton(net, MSG(8, "Edit Connections..."), NetEditCB);
        XtAddCallback(net->list, XmNdefaultActionCallback, NetConnectCB,
                      (XtPointer) net);
        _DtTurnOffHourGlass(shell);
    }
    if (XtIsManaged(net->dialog))
        NetRefresh(net);
    else
        XtManageChild(net->dialog);
    XMapRaised(style.display, XtWindow(XtParent(net->dialog)));
}

/* ------------------------------------------------------------------ */
/* Bluetooth (BlueZ / bluetoothctl)                                   */
/* ------------------------------------------------------------------ */

static Panel *bt = NULL;
static char  *btPaired = NULL;		/* bluetoothctl output, kept */
static char   btStatus[300];

/* More devices than anyone has nearby: the rest of a broken or
 * hostile bluetoothctl's output is not listed. */
#define BT_MAX_DEVICES 256

static void
BtShowList(Panel *p, char *all, char *connected)
{
    char *line, label[400], *mac, *name;

    PanelClearItems(p);
    while (p->nItems < BT_MAX_DEVICES && (line = NextLine(&all)) != NULL)
    {
        /* "Device AA:BB:CC:DD:EE:FF Name" */
        if (strncmp(line, "Device ", 7) != 0)
            continue;
        mac = line + 7;
        name = strchr(mac, ' ');
        /* an address is 17 characters; anything much longer is not one
         * (and would not fit in the label) */
        if (!name || name == mac || name - mac > 64)
            continue;
        *name++ = '\0';
        sprintf(label, "%.200s   (%s)%.100s", name, mac,
                connected && strstr(connected, mac)
                    ? MSG(30, "  - connected")
                    : (btPaired && strstr(btPaired, mac)
                        ? MSG(31, "  - paired") : ""));
        PanelAddItem(p, label, mac, NULL);
    }
    PanelBusy(p, False);
    PanelSetStatus(p, btStatus);
}

static char *btAll = NULL;

static void
BtConnectedDone(int rc, char *out, XtPointer data)
{
    BtShowList((Panel *) data, btAll, rc == 0 ? out : NULL);
    XtFree(btAll);
    btAll = NULL;
}

static void
BtPairedDone(int rc, char *out, XtPointer data)
{
    static char *conn[] = { "bluetoothctl", "devices", "Connected", NULL };

    XtFree(btPaired);
    btPaired = XtNewString(rc == 0 ? out : "");
    if (!SysCmdRun(conn, NULL, 15, BtConnectedDone, data))
        BtConnectedDone(-1, "", data);
}

static void
BtDevicesDone(int rc, char *out, XtPointer data)
{
    static char *paired[] = { "bluetoothctl", "devices", "Paired", NULL };

    XtFree(btAll);
    btAll = XtNewString(rc == 0 ? out : "");
    if (!SysCmdRun(paired, NULL, 15, BtPairedDone, data))
        BtPairedDone(-1, "", data);
}

static void
BtShowDone(int rc, char *out, XtPointer data)
{
    Panel *p = (Panel *) data;
    Boolean powered = (strstr(out, "Powered: yes") != NULL);
    static char *devices[] = { "bluetoothctl", "devices", NULL };

    if (rc != 0 || strstr(out, "No default controller") ||
        !strstr(out, "Controller"))
    {
        PanelClearItems(p);
        PanelBusy(p, True);
        PanelSetStatus(p, MSG(32, "No Bluetooth adapter found."));
        return;
    }
    XmToggleButtonGadgetSetState(p->toggle, powered, False);
    strcpy(btStatus, powered ? MSG(33, "Bluetooth is on.")
                             : MSG(34, "Bluetooth is off."));
    if (!SysCmdRun(devices, NULL, 15, BtDevicesDone, data))
        BtDevicesDone(-1, "", data);
}

static void
BtRefresh(Panel *p)
{
    static char *show[] = { "bluetoothctl", "show", NULL };

    if (!SysCmdHave("bluetoothctl"))
    {
        PanelBusy(p, True);
        PanelSetStatus(p, MSG(35,
            "Bluetooth settings need BlueZ (bluetoothctl)."));
        return;
    }
    PanelBusy(p, True);
    if (!SysCmdRun(show, NULL, 15, BtShowDone, (XtPointer) p))
        PanelBusy(p, False);
}

static void
BtActionDone(int rc, char *out, XtPointer data)
{
    Panel *p = (Panel *) data;

    PanelBusy(p, False);
    if (rc != 0 || strstr(out, "Failed") || strstr(out, "not available"))
        PanelShowFailure(p, MSG(36, "The Bluetooth command failed:"), out);
    BtRefresh(p);
}

/* bluetoothctl CMD [selected device] */
static void
BtRun(Panel *p, char *cmd, Boolean needDevice, int timeout)
{
    char *argv[6];
    int   row = PanelSelected(p), n = 0;

    if (needDevice && row < 0)
        return;
    argv[n++] = "bluetoothctl";
    if (strcmp(cmd, "scan") == 0)
    {
        argv[n++] = "--timeout";
        argv[n++] = "12";
        argv[n++] = "scan";
        argv[n++] = "on";
    }
    else
    {
        argv[n++] = cmd;
        if (needDevice)
            argv[n++] = p->keys[row];
    }
    argv[n] = NULL;
    PanelBusy(p, True);
    if (!SysCmdRun(argv, NULL, timeout, BtActionDone, (XtPointer) p))
        BtActionDone(-1, "", (XtPointer) p);
}

static void BtScanCB(Widget w, XtPointer c, XtPointer d)
    { BtRun((Panel *) c, "scan", False, 25); }
static void BtConnectCB(Widget w, XtPointer c, XtPointer d)
    { BtRun((Panel *) c, "connect", True, 40); }
static void BtDisconnectCB(Widget w, XtPointer c, XtPointer d)
    { BtRun((Panel *) c, "disconnect", True, 20); }
static void BtRemoveCB(Widget w, XtPointer c, XtPointer d)
    { BtRun((Panel *) c, "remove", True, 20); }

/* Pairing, then trusting so it reconnects by itself. */
static void
BtPairDone(int rc, char *out, XtPointer data)
{
    Panel *p = (Panel *) data;
    int    row = PanelSelected(p);
    char  *argv[4];

    if (rc != 0 || strstr(out, "Failed") || row < 0)
    {
        BtActionDone(rc ? rc : 1, out, data);
        return;
    }
    argv[0] = "bluetoothctl"; argv[1] = "trust"; argv[2] = p->keys[row];
    argv[3] = NULL;
    if (!SysCmdRun(argv, NULL, 15, BtActionDone, data))
        BtActionDone(-1, "", data);
}

static void
BtPairCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p);
    char  *argv[4];

    if (row < 0)
        return;
    argv[0] = "bluetoothctl"; argv[1] = "pair"; argv[2] = p->keys[row];
    argv[3] = NULL;
    PanelBusy(p, True);
    if (!SysCmdRun(argv, NULL, 40, BtPairDone, (XtPointer) p))
        BtActionDone(-1, "", (XtPointer) p);
}

static void
BtToggleCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    XmToggleButtonCallbackStruct *cb =
        (XmToggleButtonCallbackStruct *) call_data;
    char *argv[4];

    argv[0] = "bluetoothctl"; argv[1] = "power";
    argv[2] = cb->set ? "on" : "off"; argv[3] = NULL;
    PanelBusy(p, True);
    if (!SysCmdRun(argv, NULL, 15, BtActionDone, (XtPointer) p))
        BtActionDone(-1, "", (XtPointer) p);
}

void
popup_bluetoothBB(Widget shell)
{
    if (!bt)
    {
        _DtTurnOnHourGlass(shell);
        bt = PanelCreate(shell, "bluetoothDialog",
                         MSG(20, "Settings - Bluetooth"),
                         MSG(21, "Bluetooth"));
        bt->refresh = BtRefresh;
        XtAddCallback(bt->toggle, XmNvalueChangedCallback, BtToggleCB,
                      (XtPointer) bt);
        PanelButton(bt, MSG(22, "Scan"), BtScanCB);
        PanelButton(bt, MSG(23, "Pair"), BtPairCB);
        PanelButton(bt, MSG(24, "Connect"), BtConnectCB);
        PanelButton(bt, MSG(25, "Disconnect"), BtDisconnectCB);
        PanelButton(bt, MSG(26, "Remove"), BtRemoveCB);
        _DtTurnOffHourGlass(shell);
    }
    if (XtIsManaged(bt->dialog))
        BtRefresh(bt);
    else
        XtManageChild(bt->dialog);
    XMapRaised(style.display, XtWindow(XtParent(bt->dialog)));
}

/* ------------------------------------------------------------------ */
/* Updates                                                            */
/* ------------------------------------------------------------------ */

typedef struct {
    char *tool;		/* detected by this program */
    char *list[8];	/* lists pending updates without root, or NULL */
    char *update;	/* run in a terminal, after the root prefix */
    char *item;		/* only list lines starting with one of these
			 * ("|" between them) are updates */
    int   timeout;	/* seconds for the list (0: 120) */
} UpdBackend;

static UpdBackend backends[] = {
    /* Gentoo first: it may have PackageKit installed but not working.
     * Working out @world can take minutes on a slow computer. */
    { "emerge",  { "emerge", "--pretend", "--quiet", "--update", "--deep",
                   "--newuse", "@world", NULL },
                 "@emerge --sync && @emerge --ask --verbose --update --deep "
                 "--newuse @world",
                 "[ebuild|[binary|[blocks", 900 },
    { "pkcon",   { "pkcon", "--plain", "get-updates", NULL },
                 "pkcon update" },
    { "apt-get", { "apt", "list", "--upgradable", NULL },
                 "@apt-get update && @apt-get full-upgrade" },
    { "dnf",     { "dnf", "-q", "check-update", NULL },
                 "@dnf upgrade" },
    { "zypper",  { "zypper", "-q", "list-updates", NULL },
                 "@zypper update" },
    { "pacman",  { "checkupdates", NULL },
                 "@pacman -Syu" },
    { "pkgin",   { NULL },  "@pkgin update && @pkgin upgrade" },
    { "pkg_add", { NULL },  "@pkg_add -u && @syspatch" },
    { "pkg",     { NULL },  "@pkg upgrade" },
};

static Panel      *upd = NULL;
static UpdBackend *updBackend = NULL;

static UpdBackend *
UpdDetect(void)
{
    int i;

    for (i = 0; i < (int) XtNumber(backends); i++)
        if (SysCmdHave(backends[i].tool))
            return &backends[i];
    return NULL;
}

/* Which line of a backend's list output names an update. */
static Boolean
UpdIsItem(char *line)
{
    if (updBackend && updBackend->item)
    {
        const char *p = updBackend->item, *bar;
        size_t n;

        for (;; p = bar + 1)
        {
            bar = strchr(p, '|');
            n = bar ? (size_t) (bar - p) : strlen(p);
            if (strncmp(line, p, n) == 0)
                return True;
            if (!bar)
                return False;
        }
    }
    if (!*line || strncmp(line, "Listing", 7) == 0 ||
        strncmp(line, "Results:", 8) == 0 ||
        strncmp(line, "Transaction", 11) == 0 ||
        strncmp(line, "Status", 6) == 0 ||
        strncmp(line, "Percentage", 10) == 0 ||
        strncmp(line, "Loading", 7) == 0 ||
        strncmp(line, "There are no", 12) == 0 ||
        strncmp(line, "WARNING", 7) == 0 ||
        strncmp(line, "S |", 3) == 0 || strncmp(line, "--", 2) == 0 ||
        strncmp(line, "Last metadata", 13) == 0 ||
        strncmp(line, "@@", 2) == 0)
        return False;
    return True;
}

#define UPD_MAX_ROWS 2000

static void
UpdListDone(int rc, char *out, XtPointer data)
{
    Panel *p = (Panel *) data;
    char  *line, label[300], when[64], status[300];
    time_t now = time(NULL);
    int    count = 0;

    PanelClearItems(p);
    /* dnf check-update exits 100 when there are updates; emerge fails
     * when the updates need attention (a blocker, a USE change), but
     * still lists them */
    if (rc == 0 || rc == 100 || rc == 2 /* checkupdates: none */ ||
        (updBackend && updBackend->item))
        while ((line = NextLine(&out)) != NULL)
            if (UpdIsItem(line))
            {
                /* all are counted; a list of thousands is only slow */
                if (++count > UPD_MAX_ROWS)
                    continue;
                sprintf(label, "%.290s", line);
                PanelAddItem(p, label, NULL, NULL);
            }
    PanelBusy(p, False);
    strftime(when, sizeof(when), "%H:%M", localtime(&now));
    if (count > 0)
        sprintf(status, "%d %.100s (%s)", count,
                MSG(42, "updates available"), when);
    else
        sprintf(status, "%.100s (%s)",
                MSG(43, "No updates found."), when);
    PanelSetStatus(p, status);
}

static void
UpdRefresh(Panel *p)
{
    if (!updBackend && !(updBackend = UpdDetect()))
    {
        PanelBusy(p, True);
        PanelSetStatus(p, MSG(44, "No supported package manager found."));
        return;
    }
    if (!updBackend->list[0])
    {
        PanelSetStatus(p, MSG(45,
            "Press Update Now to update this system in a terminal."));
        return;
    }
    PanelBusy(p, True);
    if (!SysCmdRun(updBackend->list, NULL,
                   updBackend->timeout ? updBackend->timeout : 120,
                   UpdListDone, (XtPointer) p))
        PanelBusy(p, False);
}

static void
UpdRefreshDone(int rc, char *out, XtPointer data)
{
    UpdRefresh((Panel *) data);
}

/* PackageKit can refresh its cache without root; the others list what
 * the last refresh found and update the cache in the terminal. */
static void
UpdCheckCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    static char *refresh[] = { "pkcon", "refresh", NULL };

    if (updBackend && strcmp(updBackend->tool, "pkcon") == 0)
    {
        PanelBusy(p, True);
        if (SysCmdRun(refresh, NULL, 300, UpdRefreshDone, (XtPointer) p))
            return;
    }
    UpdRefresh(p);
}

/* The update command with "@" replaced by sudo, doas or nothing (then
 * the whole command runs under "su root -c"). */
static void
UpdNowCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    char *prefix, *cmd, *src, *dst;
    Boolean useSu = False;

    if (!updBackend)
        return;
    if (SysCmdHave("sudo"))
        prefix = "sudo ";
    else if (SysCmdHave("doas"))
        prefix = "doas ";
    else
    {
        prefix = "";
        useSu = (strchr(updBackend->update, '@') != NULL);
    }

    cmd = XtMalloc(2 * strlen(updBackend->update) + 64);
    dst = cmd;
    if (useSu)
    {
        strcpy(dst, "su root -c '");
        dst += strlen(dst);
    }
    for (src = updBackend->update; *src; src++)
    {
        if (*src == '@')
        {
            strcpy(dst, prefix);
            dst += strlen(prefix);
        }
        else
            *dst++ = *src;
    }
    *dst = '\0';
    if (useSu)
        strcat(cmd, "'");

    SysCmdTerminal(MSG(46, "System Update"), cmd);
    XtFree(cmd);
}

/* topgrade (when installed) updates everything it finds: the system's
 * packages, Flatpak, Snap, firmware, language package managers...  It
 * asks for the root password itself (sudo/doas). */
static void
UpdTopgradeCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    SysCmdTerminal(MSG(111, "Update Everything"), "topgrade");
}

/* The desktop itself, from the git checkout it was installed from:
 * dtupdate shows what is new, asks, rebuilds and installs. */
static void
UpdDesktopCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    SysCmdTerminal(MSG(201, "Update Desktop from Source"),
                   CDE_INSTALLATION_TOP "/bin/dtupdate");
}

void
popup_updatesBB(Widget shell)
{
    if (!upd)
    {
        _DtTurnOnHourGlass(shell);
        upd = PanelCreate(shell, "updatesDialog",
                          MSG(40, "Settings - Updates"), NULL);
        upd->refresh = UpdRefresh;
        PanelButton(upd, MSG(41, "Check for Updates"), UpdCheckCB);
        PanelButton(upd, MSG(47, "Update Now..."), UpdNowCB);
        if (SysCmdHave("topgrade"))
            PanelButton(upd, MSG(110, "Update Everything (topgrade)..."),
                        UpdTopgradeCB);
        if (access(CDE_INSTALLATION_TOP "/config/source-dir", R_OK) == 0)
            PanelButton(upd, MSG(200, "Update Desktop from Source..."),
                        UpdDesktopCB);
        _DtTurnOffHourGlass(shell);
    }
    if (XtIsManaged(upd->dialog))
        UpdRefresh(upd);
    else
        XtManageChild(upd->dialog);
    XMapRaised(style.display, XtWindow(XtParent(upd->dialog)));
}

/* ------------------------------------------------------------------ */
/* Autostart (XDG autostart entries, like other session managers)     */
/* ------------------------------------------------------------------ */

static Panel *aut = NULL;
static Widget autPrompt = NULL;

/* $XDG_CONFIG_HOME/autostart, else ~/.config/autostart */
static void
AutUserDir(char *buf, size_t len)
{
    char *c = getenv("XDG_CONFIG_HOME");

    if (c && *c && strlen(c) + 12 < len)
        sprintf(buf, "%s/autostart", c);
    else
        sprintf(buf, "%.*s/.config/autostart", (int) len - 20, style.home);
}

/* Create the config directory (0700, as the XDG spec asks) and its
 * autostart directory if they don't exist yet. */
static void
AutEnsureUserDir(void)
{
    char dir[1100], *c = getenv("XDG_CONFIG_HOME");

    if (c && *c)
        sprintf(dir, "%.1000s", c);
    else
        sprintf(dir, "%.1000s/.config", style.home);
    (void) mkdir(dir, 0700);
    AutUserDir(dir, sizeof(dir));
    (void) mkdir(dir, 0755);
}

typedef struct {
    char name[200];
    Boolean hidden, enabledKey, forCDE;
} AutInfo;

/* Is CDE in a "A;B;C" list? */
static Boolean
AutListHasCDE(const char *list)
{
    char buf[512], *t;

    sprintf(buf, "%.500s", list);
    for (t = strtok(buf, ";"); t; t = strtok(NULL, ";"))
        if (strcmp(t, "CDE") == 0)
            return True;
    return False;
}

static Boolean
AutRead(const char *path, AutInfo *ai)
{
    FILE *fp = fopen(path, "r");
    char  line[1024], *v;
    Boolean inEntry = False;

    memset(ai, 0, sizeof(*ai));
    ai->enabledKey = True;
    ai->forCDE = True;
    if (!fp)
        return False;
    while (fgets(line, sizeof(line), fp))
    {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '[')
        {
            inEntry = (strcmp(line, "[Desktop Entry]") == 0);
            continue;
        }
        if (!inEntry || !(v = strchr(line, '=')))
            continue;
        *v++ = '\0';
        if (strcmp(line, "Name") == 0)
            sprintf(ai->name, "%.190s", v);
        else if (strcmp(line, "Hidden") == 0)
            ai->hidden = (strcmp(v, "true") == 0);
        else if (strcmp(line, "X-GNOME-Autostart-enabled") == 0)
            ai->enabledKey = (strcmp(v, "false") != 0);
        else if (strcmp(line, "OnlyShowIn") == 0)
            ai->forCDE = ai->forCDE && AutListHasCDE(v);
        else if (strcmp(line, "NotShowIn") == 0)
            ai->forCDE = ai->forCDE && !AutListHasCDE(v);
    }
    fclose(fp);
    return True;
}

/* Copy 'from' (or nothing) to 'to', with Hidden= set to 'hidden';
 * written to a temporary file and renamed. */
static Boolean
AutWrite(const char *from, const char *to, Boolean hidden)
{
    char  tmp[1100], line[1024];
    FILE *in = from ? fopen(from, "r") : NULL, *out;
    int   fd;
    Boolean inEntry = False, done = False;

    sprintf(tmp, "%.1080s.XXXXXX", to);
    if ((fd = mkstemp(tmp)) < 0 || (out = fdopen(fd, "w")) == NULL)
    {
        if (fd >= 0) close(fd);
        if (in) fclose(in);
        return False;
    }
    while (in && fgets(line, sizeof(line), in))
    {
        if (line[0] == '[')
        {
            if (inEntry && !done)
            {
                fprintf(out, "Hidden=%s\n", hidden ? "true" : "false");
                done = True;
            }
            inEntry = (strncmp(line, "[Desktop Entry]", 15) == 0);
        }
        else if (inEntry && strncmp(line, "Hidden=", 7) == 0)
            continue;
        fputs(line, out);
    }
    if (!done)
        fprintf(out, "Hidden=%s\n", hidden ? "true" : "false");
    if (in)
        fclose(in);
    fchmod(fd, 0644);
    if (fclose(out) != 0 || rename(tmp, to) != 0)
    {
        unlink(tmp);
        return False;
    }
    return True;
}

/* keys[]: file name; extra[]: "u" user-only, "s" system-only,
 * "o" user override of a system entry. */
static void
AutAddDir(Panel *p, const char *dir, const char *kind)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char path[1200], label[400];
    AutInfo ai;
    int i;
    size_t len;

    if (!d)
        return;
    while ((e = readdir(d)) != NULL)
    {
        len = strlen(e->d_name);
        if (len < 9 || strcmp(e->d_name + len - 8, ".desktop") != 0)
            continue;
        for (i = 0; i < p->nItems; i++)
            if (strcmp(p->keys[i], e->d_name) == 0)
                break;
        if (i < p->nItems)
        {
            if (strcmp(kind, "s") == 0 && strcmp(p->extra[i], "u") == 0)
            {
                XtFree(p->extra[i]);
                p->extra[i] = XtNewString("o");
            }
            continue;		/* the user's copy wins */
        }
        sprintf(path, "%.1000s/%.190s", dir, e->d_name);
        if (!AutRead(path, &ai))
            continue;
        sprintf(label, "[%s] %.190s%s",
                (!ai.hidden && ai.enabledKey) ? "x" : " ",
                ai.name[0] ? ai.name : e->d_name,
                ai.forCDE ? "" : MSG(56, "   (other desktops only)"));
        PanelAddItem(p, label, e->d_name, kind);
    }
    closedir(d);
}

static void
AutRefresh(Panel *p)
{
    char dir[1100], dirs[1100], *t;
    char *c = getenv("XDG_CONFIG_DIRS");

    PanelClearItems(p);
    AutUserDir(dir, sizeof(dir));
    AutAddDir(p, dir, "u");
    sprintf(dirs, "%.1000s", (c && *c) ? c : "/etc/xdg");
    for (t = strtok(dirs, ":"); t; t = strtok(NULL, ":"))
    {
        sprintf(dir, "%.1000s/autostart", t);
        AutAddDir(p, dir, "s");
    }
    PanelBusy(p, False);
    PanelSetStatus(p, MSG(51,
        "Applications started when you log in ([x] = on):"));
}

/* Path of entry 'row': the user's copy if there is one. */
static Boolean
AutFindSystem(const char *file, char *path, size_t len)
{
    char dirs[1100], *t, *c = getenv("XDG_CONFIG_DIRS");

    sprintf(dirs, "%.1000s", (c && *c) ? c : "/etc/xdg");
    for (t = strtok(dirs, ":"); t; t = strtok(NULL, ":"))
    {
        sprintf(path, "%.900s/autostart/%.190s", t, file);
        if (access(path, R_OK) == 0)
            return True;
    }
    return False;
}

static void
AutToggleCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel  *p = (Panel *) client_data;
    int     row = PanelSelected(p);
    char    dir[1100], user[1300], sys[1300];
    AutInfo ai;
    Boolean ok;

    if (row < 0)
        return;
    AutUserDir(dir, sizeof(dir));
    sprintf(user, "%.1080s/%.190s", dir, p->keys[row]);
    if (strcmp(p->extra[row], "s") == 0)
    {
        /* disable a system entry: an override in the user's directory */
        if (!AutFindSystem(p->keys[row], sys, sizeof(sys)))
            return;
        AutEnsureUserDir();
        ok = AutWrite(sys, user, True);
    }
    else
    {
        AutRead(user, &ai);
        ok = AutWrite(user, user, !ai.hidden);
    }
    if (!ok)
        ErrDialog(MSG(57, "The autostart entry could not be changed."),
                  style.shell);
    AutRefresh(p);
}

static void
AutRemoveCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p);
    char   dir[1100], user[1300];

    if (row < 0)
        return;
    if (strcmp(p->extra[row], "u") != 0)
    {
        ErrDialog(MSG(58, "This entry comes with the system: turn it\n"
                          "off instead of removing it."), style.shell);
        return;
    }
    AutUserDir(dir, sizeof(dir));
    sprintf(user, "%.1080s/%.190s", dir, p->keys[row]);
    unlink(user);
    AutRefresh(p);
}

static void
AutPromptDoneCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    XmSelectionBoxCallbackStruct *cb =
        (XmSelectionBoxCallbackStruct *) call_data;
    char *cmd = NULL, dir[1100], file[1300], name[64], tmp[1310], *s;
    FILE *fp;
    int   fd, i, n;

    XtUnmanageChild(autPrompt);
    if (cb->reason != XmCR_OK ||
        !XmStringGetLtoR(cb->value, XmFONTLIST_DEFAULT_TAG, &cmd) ||
        !cmd || !*cmd || strchr(cmd, '\n'))
    {
        XtFree(cmd);
        return;
    }
    /* file name from the program name: letters, digits, "-_." */
    s = cmd + strspn(cmd, " \t");
    for (n = 0; *s && *s != ' ' && n < 40; s++)
    {
        if (*s == '/')
            n = 0;
        else if ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') ||
                 (*s >= '0' && *s <= '9') || *s == '-' || *s == '_')
            name[n++] = *s;
    }
    name[n] = '\0';
    if (!n)
        strcpy(name, "command");

    AutUserDir(dir, sizeof(dir));
    AutEnsureUserDir();
    for (i = 0; i < 100; i++)
    {
        if (i)
            sprintf(file, "%.1080s/%s-%d.desktop", dir, name, i);
        else
            sprintf(file, "%.1080s/%s.desktop", dir, name);
        if (access(file, F_OK) != 0)
            break;
    }
    sprintf(tmp, "%s.XXXXXX", file);
    if ((fd = mkstemp(tmp)) >= 0 && (fp = fdopen(fd, "w")) != NULL)
    {
        fprintf(fp, "[Desktop Entry]\nType=Application\nName=%s\n"
                    "Exec=%s\nX-CDE-Added=true\n", name, cmd);
        fchmod(fd, 0644);
        if (fclose(fp) != 0 || rename(tmp, file) != 0)
            unlink(tmp);
    }
    else if (fd >= 0)
        close(fd);
    XtFree(cmd);
    AutRefresh(p);
}

static void
AutAddCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    XmString s;

    if (!autPrompt)
    {
        autPrompt = XmCreatePromptDialog(style.shell, "autostartAdd",
                                         NULL, 0);
        XtVaSetValues(XtParent(autPrompt), XmNtitle,
                      MSG(53, "Settings - Add Application"), NULL);
        s = CMPSTR(MSG(54, "Command to run when you log in:"));
        XtVaSetValues(autPrompt, XmNselectionLabelString, s, NULL);
        XmStringFree(s);
        XtAddCallback(autPrompt, XmNokCallback, AutPromptDoneCB, client_data);
        XtAddCallback(autPrompt, XmNcancelCallback, AutPromptDoneCB,
                      client_data);
        XtUnmanageChild(XmSelectionBoxGetChild(autPrompt,
                                               XmDIALOG_HELP_BUTTON));
    }
    XtManageChild(autPrompt);
}

void
popup_autostartBB(Widget shell)
{
    if (!aut)
    {
        aut = PanelCreate(shell, "autostartDialog",
                          MSG(50, "Settings - Autostart"), NULL);
        aut->refresh = AutRefresh;
        PanelButton(aut, MSG(52, "Turn On/Off"), AutToggleCB);
        PanelButton(aut, MSG(55, "Add..."), AutAddCB);
        PanelButton(aut, MSG(59, "Remove"), AutRemoveCB);
        XtAddCallback(aut->list, XmNdefaultActionCallback, AutToggleCB,
                      (XtPointer) aut);
    }
    if (XtIsManaged(aut->dialog))
        AutRefresh(aut);
    else
        XtManageChild(aut->dialog);
    XMapRaised(style.display, XtWindow(XtParent(aut->dialog)));
}


/* ------------------------------------------------------------------ */
/* Front Panel: which application each button opens                   */
/* ------------------------------------------------------------------ */

/*
 * The main panel's buttons, and the items in their drawers (subpanels),
 * come from dtwm.fp.  Changes are written to ~/.dt/types/clanker-panel.fp
 * and clanker-panel.dt, and dtwm is restarted to show them:
 *
 *   a changed button    a CONTROL of the same name, which replaces the
 *                       system one (its drawer stays attached), running
 *                       action ClankerPanel<name>;
 *   an added item       a CONTROL in the button's drawer, running action
 *                       ClankerItem<n>; a button without a drawer gets
 *                       one (SUBPANEL Clanker<name>Drawer);
 *   a removed item      the system CONTROL with DELETE True.
 *
 * Comment lines in the .fp file remember the choices:
 *   "#@ control<TAB>label<TAB>command"
 *   "#@+ button<TAB>label<TAB>command<TAB>icon"
 *   "#@- control<TAB>subpanel"
 */

#define FP_MAX 64
#define FP_APPS_MAX 1000

typedef struct {
    char name[64], label[128], icon[256], pos[16], action[128], sub[64];
} FpControl;				/* a main panel button */

typedef struct {
    char name[64], sub[64], label[128];
} FpItem;				/* a system drawer item */

typedef struct {
    char control[64], label[128], exec[1024];
} FpChoice;				/* a changed button */

typedef struct {
    char parent[64], label[128], exec[1024], icon[256];
} FpAdd;				/* an added drawer item */

typedef struct {
    char name[64], sub[64];
} FpDel;				/* a removed drawer item */

static Panel    *fpPanel = NULL;
static Widget    fpChooser = NULL;
static FpControl fpControls[FP_MAX];
static int       fpNControls;
static FpItem    fpItems[FP_MAX];
static int       fpNItems;
static FpChoice  fpChoices[FP_MAX];
static int       fpNChoices;
static FpAdd     fpAdds[FP_MAX];
static int       fpNAdds;
static FpDel     fpDels[FP_MAX];
static int       fpNDels;
static char     *fpAppName[FP_APPS_MAX], *fpAppExec[FP_APPS_MAX],
                *fpAppIcon[FP_APPS_MAX];
/* ";Cat1;Cat2;" from Categories=, and whether the application suits a
 * drawer found by itself (PanelApps.c): shown in this desktop, not in
 * a terminal, and not one of CDE's own (cde-*.desktop). */
static char     *fpAppCats[FP_APPS_MAX];
static Boolean   fpAppPanelOk[FP_APPS_MAX];
static int       fpNApps;
static Boolean   fpChooseAdd;		/* the chooser adds to a drawer */
static char      fpChooseFor[64];	/* ...of this button */
/* The chooser's list, sorted by name, and what typing has narrowed it
 * to: typing in the text field filters the list (any part of the name,
 * any case), so one application among hundreds is quick to find. */
static int *fpOrder = NULL, fpNOrder = 0;
static int  fpFirstShown = -1;		/* first match, for Enter */


static void
FpUserFile(char *buf, size_t len, const char *ext)
{
    snprintf(buf, len, "%s/.dt/types/clanker-panel.%s", style.home, ext);
}

static char *
FpTrim(char *s)
{
    char *e;

    while (*s == ' ' || *s == '\t')
        s++;
    e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\n' ||
                     e[-1] == '\r'))
        *--e = '\0';
    return s;
}

/* The system dtwm.fp, for the session's language or C. */
static FILE *
FpOpenSystem(void)
{
    const char *dirs[] = { CDE_CONFIGURATION_TOP, CDE_INSTALLATION_TOP };
    const char *lang = getenv("LANG");
    char path[1024];
    FILE *fp;
    int i, j;

    for (i = 0; i < 2; i++)
        for (j = 0; j < 2; j++)
        {
            const char *l = j == 0 ? lang : "C";

            if (!l || !*l)
                continue;
            snprintf(path, sizeof(path), "%s/appconfig/types/%s/dtwm.fp",
                     dirs[i], l);
            if ((fp = fopen(path, "r")) != NULL)
                return fp;
        }
    return NULL;
}

/* The main panel's buttons that run an action, their drawers, and the
 * items in those drawers. */
static void
FpReadControls(void)
{
    FILE *fp = FpOpenSystem();
    char  line[512], *t, *v;
    char  kind = 0, name[64], container[64], ctype[32], type[32],
          label[128], icon[256], pos[16], action[128];
    char  subName[FP_MAX][64], subParent[FP_MAX][64];
    int   nSubs = 0, i, j;

    fpNControls = fpNItems = 0;
    if (!fp)
        return;
    while (fgets(line, sizeof(line), fp))
    {
        t = FpTrim(line);
        if (*t == '#' || !*t)
            continue;
        if (strncmp(t, "CONTROL ", 8) == 0 || strncmp(t, "SUBPANEL ", 9) == 0)
        {
            kind = *t;
            snprintf(name, sizeof(name), "%s", FpTrim(strchr(t, ' ') + 1));
            container[0] = ctype[0] = type[0] = label[0] = icon[0] =
                pos[0] = action[0] = '\0';
            continue;
        }
        if (!kind)
            continue;
        if (*t == '}')
        {
            if (kind == 'S' && nSubs < FP_MAX)
            {
                snprintf(subName[nSubs], 64, "%s", name);
                snprintf(subParent[nSubs], 64, "%s", container);
                nSubs++;
            }
            else if (kind == 'C' && strcmp(ctype, "SUBPANEL") == 0 &&
                     fpNItems < FP_MAX)
            {
                FpItem *it = &fpItems[fpNItems++];

                snprintf(it->name, sizeof(it->name), "%s", name);
                snprintf(it->sub, sizeof(it->sub), "%s", container);
                snprintf(it->label, sizeof(it->label), "%s",
                         label[0] ? label : name);
            }
            else if (kind == 'C' && strcmp(container, "Top") == 0 &&
                     strcmp(type, "icon") == 0 && action[0] &&
                     fpNControls < FP_MAX)
            {
                FpControl *c = &fpControls[fpNControls++];

                memset(c, 0, sizeof(*c));
                snprintf(c->name, sizeof(c->name), "%s", name);
                snprintf(c->label, sizeof(c->label), "%s",
                         label[0] ? label : name);
                snprintf(c->icon, sizeof(c->icon), "%s", icon);
                snprintf(c->pos, sizeof(c->pos), "%s", pos);
                snprintf(c->action, sizeof(c->action), "%s", action);
            }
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
        else if (strcmp(t, "CONTAINER_TYPE") == 0)
            snprintf(ctype, sizeof(ctype), "%s", v);
        else if (strcmp(t, "TYPE") == 0)
            snprintf(type, sizeof(type), "%s", v);
        else if (strcmp(t, "LABEL") == 0)
            snprintf(label, sizeof(label), "%s", v);
        else if (strcmp(t, "ICON") == 0)
            snprintf(icon, sizeof(icon), "%s", v);
        else if (strcmp(t, "POSITION_HINTS") == 0)
            snprintf(pos, sizeof(pos), "%s", v);
        else if (strcmp(t, "PUSH_ACTION") == 0)
            snprintf(action, sizeof(action), "%s", v);
    }
    fclose(fp);

    for (i = 0; i < fpNControls; i++)
        for (j = 0; j < nSubs; j++)
            if (strcmp(subParent[j], fpControls[i].name) == 0)
                snprintf(fpControls[i].sub, 64, "%s", subName[j]);
}

/* Split "a<TAB>b<TAB>..." into n fields; False if there are fewer. */
static Boolean
FpFields(char *t, char **f, int n)
{
    int i;

    for (i = 0; i < n; i++)
    {
        f[i] = t;
        t = strchr(t, '\t');
        if (t)
            *t++ = '\0';
        else if (i < n - 1)
            return False;
    }
    return True;
}

static void
FpReadChoices(void)
{
    char  path[1100], line[1600], *f[4], *t;
    FILE *fp;

    fpNChoices = fpNAdds = fpNDels = 0;
    FpUserFile(path, sizeof(path), "fp");
    if ((fp = fopen(path, "r")) == NULL)
        return;
    while (fgets(line, sizeof(line), fp))
    {
        line[strcspn(line, "\r\n")] = '\0';
        if (strncmp(line, "#@+ ", 4) == 0 && fpNAdds < FP_MAX)
        {
            FpAdd *a = &fpAdds[fpNAdds];

            if (!FpFields(line + 4, f, 4))
                continue;
            snprintf(a->parent, sizeof(a->parent), "%s", f[0]);
            snprintf(a->label, sizeof(a->label), "%s", f[1]);
            snprintf(a->exec, sizeof(a->exec), "%s", f[2]);
            snprintf(a->icon, sizeof(a->icon), "%s", f[3]);
            fpNAdds++;
        }
        else if (strncmp(line, "#@- ", 4) == 0 && fpNDels < FP_MAX)
        {
            if (!FpFields(line + 4, f, 2))
                continue;
            snprintf(fpDels[fpNDels].name, 64, "%s", f[0]);
            snprintf(fpDels[fpNDels].sub, 64, "%s", f[1]);
            fpNDels++;
        }
        else if (strncmp(line, "#@ ", 3) == 0 && fpNChoices < FP_MAX)
        {
            t = line + 3;
            if (!FpFields(t, f, 3))
                continue;
            snprintf(fpChoices[fpNChoices].control, 64, "%s", f[0]);
            snprintf(fpChoices[fpNChoices].label, 128, "%s", f[1]);
            snprintf(fpChoices[fpNChoices].exec, 1024, "%s", f[2]);
            fpNChoices++;
        }
    }
    fclose(fp);
}

static FpChoice *
FpChoiceFor(const char *control)
{
    int i;

    for (i = 0; i < fpNChoices; i++)
        if (strcmp(fpChoices[i].control, control) == 0)
            return &fpChoices[i];
    return NULL;
}

static FpControl *
FpControlNamed(const char *name)
{
    int i;

    for (i = 0; i < fpNControls; i++)
        if (strcmp(fpControls[i].name, name) == 0)
            return &fpControls[i];
    return NULL;
}

static FpItem *
FpItemNamed(const char *name)
{
    int i;

    for (i = 0; i < fpNItems; i++)
        if (strcmp(fpItems[i].name, name) == 0)
            return &fpItems[i];
    return NULL;
}

static int
FpDelIndex(const char *name)
{
    int i;

    for (i = 0; i < fpNDels; i++)
        if (strcmp(fpDels[i].name, name) == 0)
            return i;
    return -1;
}

/* The drawer of a button: the system one, or the one we add. */
static void
FpDrawerName(FpControl *c, char *buf, size_t len)
{
    if (c->sub[0])
        snprintf(buf, len, "%s", c->sub);
    else
        snprintf(buf, len, "Clanker%sDrawer", c->name);
}

/* Write both files (temporary file, then rename), or remove them when
 * nothing is changed. */
static Boolean
FpWriteChoices(void)
{
    char  fpPath[1100], dtPath[1100], tmp[1120], tmp2[1120], dir[1100],
          sub[96];
    FILE *fp, *dt;
    int   i, j, fd1, fd2;

    FpUserFile(fpPath, sizeof(fpPath), "fp");
    FpUserFile(dtPath, sizeof(dtPath), "dt");
    if (fpNChoices == 0 && fpNAdds == 0 && fpNDels == 0)
    {
        unlink(fpPath);
        unlink(dtPath);
        return True;
    }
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

    fprintf(fp, "# Front Panel changed in Settings > Front Panel.\n"
                "# Written by dtstyle; the #@ lines record the choices.\n\n");
    fprintf(dt, "# Actions for the Front Panel changed in Settings.\n"
                "# Written by dtstyle.\n\n");

    /* Changed buttons: same name, so the system one is replaced and
     * its drawer stays attached. */
    for (i = 0; i < fpNChoices; i++)
    {
        FpChoice  *ch = &fpChoices[i];
        FpControl *c = FpControlNamed(ch->control);

        if (!c)
            continue;
        fprintf(fp, "#@ %s\t%s\t%s\n", ch->control, ch->label, ch->exec);
        fprintf(fp, "CONTROL %s\n{\n  TYPE\t\t\ticon\n"
                    "  CONTAINER_NAME\tTop\n  CONTAINER_TYPE\tBOX\n"
                    "  POSITION_HINTS\t%s\n  ICON\t\t\t%s\n  LABEL\t\t\t%s\n"
                    "  PUSH_ACTION\t\tClankerPanel%s\n"
                    "  DROP_ACTION\t\tClankerPanel%s\n}\n\n",
                c->name, c->pos, c->icon, ch->label, c->name, c->name);
        fprintf(dt, "ACTION ClankerPanel%s\n{\n  LABEL\t\t%s\n"
                    "  TYPE\t\tCOMMAND\n  WINDOW_TYPE\tNO_STDIO\n"
                    "  EXEC_STRING\t%s %%Args%%\n}\n\n",
                c->name, ch->label, ch->exec);
    }

    /* Removed drawer items */
    for (i = 0; i < fpNDels; i++)
    {
        fprintf(fp, "#@- %s\t%s\n", fpDels[i].name, fpDels[i].sub);
        fprintf(fp, "CONTROL %s\n{\n  TYPE\t\t\ticon\n"
                    "  CONTAINER_NAME\t%s\n  CONTAINER_TYPE\tSUBPANEL\n"
                    "  DELETE\t\tTrue\n}\n\n", fpDels[i].name, fpDels[i].sub);
    }

    /* Added drawer items, and drawers for buttons without one */
    for (i = 0; i < fpNAdds; i++)
    {
        FpAdd     *a = &fpAdds[i];
        FpControl *c = FpControlNamed(a->parent);

        if (!c)
            continue;
        FpDrawerName(c, sub, sizeof(sub));
        for (j = 0; j < i; j++)		/* first item for this button? */
            if (strcmp(fpAdds[j].parent, a->parent) == 0)
                break;
        if (j == i && !c->sub[0])
            fprintf(fp, "SUBPANEL %s\n{\n  CONTAINER_NAME\t%s\n"
                        "  TITLE\t\t\t%s\n}\n\n", sub, c->name, c->label);
        fprintf(fp, "#@+ %s\t%s\t%s\t%s\n", a->parent, a->label, a->exec,
                a->icon);
        fprintf(fp, "CONTROL ClankerItem%d\n{\n  TYPE\t\t\ticon\n"
                    "  CONTAINER_NAME\t%s\n  CONTAINER_TYPE\tSUBPANEL\n"
                    "  POSITION_HINTS\t%d\n  ICON\t\t\t%s\n  LABEL\t\t\t%s\n"
                    "  PUSH_ACTION\t\tClankerItem%d\n"
                    "  DROP_ACTION\t\tClankerItem%d\n}\n\n",
                i + 1, sub, 50 + i, a->icon, a->label, i + 1, i + 1);
        fprintf(dt, "ACTION ClankerItem%d\n{\n  LABEL\t\t%s\n"
                    "  TYPE\t\tCOMMAND\n  WINDOW_TYPE\tNO_STDIO\n"
                    "  EXEC_STRING\t%s %%Args%%\n}\n\n",
                i + 1, a->label, a->exec);
    }

    fchmod(fd1, 0644);
    fchmod(fd2, 0644);
    if (fclose(fp) != 0 || fclose(dt) != 0 ||
        rename(tmp2, dtPath) != 0 || rename(tmp, fpPath) != 0)
    {
        unlink(tmp);
        unlink(tmp2);
        return False;
    }
    return True;
}

/* A .desktop Exec= value as a command: no field codes (%f, %U, ...). */
static void
FpExecToCommand(const char *exec, char *out, size_t len)
{
    size_t n = 0;

    for (; *exec && n + 1 < len; exec++)
    {
        if (*exec == '%')
        {
            if (exec[1] == '%')
                exec++;			/* "%%" is a literal "%": drop it */
            else if (exec[1])
                exec++;			/* a field code */
            continue;
        }
        if (*exec == '\n' || *exec == '\t')
            continue;
        out[n++] = *exec;
    }
    while (n > 0 && out[n - 1] == ' ')
        n--;
    out[n] = '\0';
}

/* An application's icon as a file dtwm can show (XPM, or PNG where
 * Motif reads it), else CDE's generic action icon. */
static void
FpIconFile(const char *icon, char *out, size_t len)
{
    static const char *sizes[] = { "32x32", "48x48", "24x24", "64x64" };
    static const char *exts[] = { ".xpm", ".png" };
    char  dirs[1100], path[1400], *t, *c;
    int   i;
    size_t n;

    snprintf(out, len, "Dtactn");
    if (!icon || !*icon || strchr(icon, '\t'))
        return;
    n = strlen(icon);
    if (icon[0] == '/')
    {
        if (n > 4 && (strcmp(icon + n - 4, ".png") == 0 ||
                      strcmp(icon + n - 4, ".xpm") == 0) &&
            access(icon, R_OK) == 0)
            snprintf(out, len, "%s", icon);
        return;
    }
    c = getenv("XDG_DATA_DIRS");
    snprintf(dirs, sizeof(dirs), "%s/.local/share:%s", style.home,
             (c && *c) ? c : "/usr/local/share:/usr/share");
    for (t = strtok(dirs, ":"); t; t = strtok(NULL, ":"))
        for (i = 0; i < (int) XtNumber(sizes); i++)
        {
            snprintf(path, sizeof(path), "%s/icons/hicolor/%s/apps/%s.png",
                     t, sizes[i], icon);
            if (access(path, R_OK) == 0)
            {
                snprintf(out, len, "%s", path);
                return;
            }
        }
    for (i = 0; i < (int) XtNumber(exts); i++)
    {
        snprintf(path, sizeof(path), "/usr/share/pixmaps/%s%s", icon, exts[i]);
        if (access(path, R_OK) == 0)
        {
            snprintf(out, len, "%s", path);
            return;
        }
    }
}

/* Whether a ";"-separated OnlyShowIn=/NotShowIn= list names this
 * desktop (XDG_CURRENT_DESKTOP, also ":"-separated; CDE by default). */
static Boolean
FpShownIn(const char *list)
{
    const char *cur = getenv("XDG_CURRENT_DESKTOP");
    char        mine[256], *t, *save = NULL;
    size_t      n;

    snprintf(mine, sizeof(mine), "%s", (cur && *cur) ? cur : "CDE");
    for (t = strtok_r(mine, ":", &save); t; t = strtok_r(NULL, ":", &save))
    {
        const char *p = list;

        n = strlen(t);
        while ((p = strstr(p, t)) != NULL)
        {
            if ((p == list || p[-1] == ';') && (p[n] == ';' || !p[n]))
                return True;
            p += n;
        }
    }
    return False;
}

static void
FpAddAppsFrom(const char *dir)
{
    DIR  *d = opendir(dir);
    struct dirent *e;
    char  path[1200], line[1024], name[128], exec[1024], icon[256], *v;
    char  cats[512];
    FILE *fp;
    size_t len;
    int   i;
    Boolean in, hide, app, ok;

    if (!d)
        return;
    while ((e = readdir(d)) != NULL && fpNApps < FP_APPS_MAX)
    {
        len = strlen(e->d_name);
        if (len < 9 || strcmp(e->d_name + len - 8, ".desktop") != 0)
            continue;
        snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        if ((fp = fopen(path, "r")) == NULL)
            continue;
        name[0] = exec[0] = icon[0] = '\0';
        snprintf(cats, sizeof(cats), ";");
        in = hide = app = False;
        ok = strncmp(e->d_name, "cde-", 4) != 0;
        while (fgets(line, sizeof(line), fp))
        {
            line[strcspn(line, "\r\n")] = '\0';
            if (line[0] == '[')
            {
                in = (strcmp(line, "[Desktop Entry]") == 0);
                continue;
            }
            if (!in || !(v = strchr(line, '=')))
                continue;
            *v++ = '\0';
            if (strcmp(line, "Name") == 0)
                snprintf(name, sizeof(name), "%s", v);
            else if (strcmp(line, "Exec") == 0)
                FpExecToCommand(v, exec, sizeof(exec));
            else if (strcmp(line, "Icon") == 0)
                snprintf(icon, sizeof(icon), "%s", v);
            else if (strcmp(line, "Type") == 0)
                app = (strcmp(v, "Application") == 0);
            else if ((strcmp(line, "NoDisplay") == 0 ||
                      strcmp(line, "Hidden") == 0) && strcmp(v, "true") == 0)
                hide = True;
            else if (strcmp(line, "Categories") == 0)
                snprintf(cats, sizeof(cats), ";%s%s", v,
                         (*v && v[strlen(v) - 1] == ';') ? "" : ";");
            else if (strcmp(line, "Terminal") == 0 && strcmp(v, "true") == 0)
                ok = False;
            else if (strcmp(line, "OnlyShowIn") == 0 &&
                     !FpShownIn(v))
                ok = False;
            else if (strcmp(line, "NotShowIn") == 0 && FpShownIn(v))
                ok = False;
        }
        fclose(fp);
        if (!app || hide || !name[0] || !exec[0] || strchr(name, '\t'))
            continue;
        for (i = 0; i < fpNApps; i++)		/* first one wins */
            if (strcmp(fpAppName[i], name) == 0)
                break;
        if (i < fpNApps)
            continue;
        fpAppName[fpNApps] = XtNewString(name);
        fpAppExec[fpNApps] = XtNewString(exec);
        fpAppIcon[fpNApps] = XtNewString(icon);
        fpAppCats[fpNApps] = XtNewString(cats);
        fpAppPanelOk[fpNApps] = ok;
        fpNApps++;
    }
    closedir(d);
}

static int
FpNameCmp(const void *a, const void *b)
{
    int ia = *(const int *) a, ib = *(const int *) b;

    return strcasecmp(fpAppName[ia], fpAppName[ib]);
}

/* Installed applications (XDG .desktop entries), sorted by name. */
static void
FpReadApps(void)
{
    char  dir[1100], dirs[1100], *t, *c;
    int   i;

    for (i = 0; i < fpNApps; i++)
    {
        XtFree(fpAppName[i]);
        XtFree(fpAppExec[i]);
        XtFree(fpAppIcon[i]);
        XtFree(fpAppCats[i]);
    }
    fpNApps = 0;
    c = getenv("XDG_DATA_HOME");
    if (c && *c)
        snprintf(dir, sizeof(dir), "%s/applications", c);
    else
        snprintf(dir, sizeof(dir), "%s/.local/share/applications", style.home);
    FpAddAppsFrom(dir);
    c = getenv("XDG_DATA_DIRS");
    snprintf(dirs, sizeof(dirs), "%s",
             (c && *c) ? c : "/usr/local/share:/usr/share");
    for (t = strtok(dirs, ":"); t; t = strtok(NULL, ":"))
    {
        snprintf(dir, sizeof(dir), "%s/applications", t);
        FpAddAppsFrom(dir);
    }
}

/*
 * One row per button ("t:<control>"), followed by the items of its
 * drawer, indented: system items ("s:<control>", or "x:<control>" when
 * removed) and added ones ("a:<index>").
 */
static void
FpRefresh(Panel *p)
{
    char label[400], key[80];
    int  i, j;

    FpReadControls();
    FpReadChoices();
    PanelClearItems(p);
    for (i = 0; i < fpNControls; i++)
    {
        FpControl *c = &fpControls[i];
        FpChoice  *ch = FpChoiceFor(c->name);

        if (ch)
            snprintf(label, sizeof(label), "%s:  %s  %s", c->label,
                     ch->label, MSG(66, "(changed)"));
        else
            snprintf(label, sizeof(label), "%s:  %s", c->label, c->action);
        snprintf(key, sizeof(key), "t:%s", c->name);
        PanelAddItem(p, label, key, ch ? "c" : "s");

        for (j = 0; c->sub[0] && j < fpNItems; j++)
        {
            FpItem *it = &fpItems[j];
            Boolean removed;

            if (strcmp(it->sub, c->sub) != 0)
                continue;
            removed = FpDelIndex(it->name) >= 0;
            snprintf(label, sizeof(label), "        %s%s%s", it->label,
                     removed ? "  " : "", removed ? MSG(90, "(removed)") : "");
            snprintf(key, sizeof(key), "%c:%s", removed ? 'x' : 's',
                     it->name);
            PanelAddItem(p, label, key, "d");
        }
        for (j = 0; j < fpNAdds; j++)
        {
            if (strcmp(fpAdds[j].parent, c->name) != 0)
                continue;
            snprintf(label, sizeof(label), "        %s  %s", fpAdds[j].label,
                     MSG(89, "(added)"));
            snprintf(key, sizeof(key), "a:%d", j);
            PanelAddItem(p, label, key, "d");
        }
    }
    PanelBusy(p, False);
    if (fpNControls)
        PanelSetStatus(p, MSG(91,
            "Front Panel buttons, each followed by the items in its drawer:"));
    else
        PanelSetStatus(p, MSG(67, "The Front Panel definition was not found."));
}

/* Save, then have the Workspace Manager rebuild the panel. */
static void
FpApply(Panel *p)
{
    if (!FpWriteChoices())
    {
        ErrDialog(MSG(65, "The Front Panel could not be changed."),
                  style.shell);
        return;
    }
    (void) PanelAppsUpdate();	/* the drawers' found items, the questions */
    _DtWmRestartNoConfirm(style.display, RootWindow(style.display, style.screenNum));
    FpRefresh(p);
}

/* The button a row belongs to: itself, or the button above it. */
static const char *
FpRowButton(Panel *p, int row)
{
    for (; row >= 0; row--)
        if (strncmp(p->keys[row], "t:", 2) == 0)
            return p->keys[row] + 2;
    return NULL;
}

static void
FpChooserDoneCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = fpPanel;
    XmSelectionBoxCallbackStruct *cb =
        (XmSelectionBoxCallbackStruct *) call_data;
    char  *text = NULL, *t, label[128], exec[1024], icon[256], *s;
    FpChoice *ch;
    int    i;

    XtUnmanageChild(fpChooser);
    if (cb->reason != XmCR_OK || !fpChooseFor[0] ||
        !XmStringGetLtoR(cb->value, XmFONTLIST_DEFAULT_TAG, &text) || !text)
        return;
    t = FpTrim(text);
    if (!*t || strchr(t, '\n') || strchr(t, '\t'))
    {
        XtFree(text);
        return;
    }
    /* an installed application by name, else a command */
    for (i = 0; i < fpNApps; i++)
        if (strcmp(fpAppName[i], t) == 0)
            break;
    /* typed part of a name and pressed Enter: the first match, unless
     * the text is a command that exists */
    if (i == fpNApps && fpFirstShown >= 0)
    {
        char cmd[256];

        snprintf(cmd, sizeof(cmd), "%.*s", (int) strcspn(t, " "), t);
        if (!SysCmdHave(cmd))
            i = fpFirstShown;
    }
    if (i < fpNApps)
    {
        snprintf(label, sizeof(label), "%s", fpAppName[i]);
        snprintf(exec, sizeof(exec), "%s", fpAppExec[i]);
        FpIconFile(fpAppIcon[i], icon, sizeof(icon));
    }
    else
    {
        FpExecToCommand(t, exec, sizeof(exec));
        s = strrchr(exec, '/');
        snprintf(label, sizeof(label), "%.*s",
                 (int) strcspn(s ? s + 1 : exec, " "), s ? s + 1 : exec);
        FpIconFile(label, icon, sizeof(icon));
    }
    XtFree(text);
    if (!exec[0])
        return;

    if (fpChooseAdd)
    {
        FpAdd *a;

        if (fpNAdds >= FP_MAX)
            return;
        a = &fpAdds[fpNAdds++];
        snprintf(a->parent, sizeof(a->parent), "%s", fpChooseFor);
        snprintf(a->label, sizeof(a->label), "%s", label);
        snprintf(a->exec, sizeof(a->exec), "%s", exec);
        snprintf(a->icon, sizeof(a->icon), "%s", icon);
        FpApply(p);
        return;
    }

    ch = FpChoiceFor(fpChooseFor);
    if (!ch)
    {
        if (fpNChoices >= FP_MAX)
            return;
        ch = &fpChoices[fpNChoices++];
        snprintf(ch->control, sizeof(ch->control), "%s", fpChooseFor);
    }
    snprintf(ch->label, sizeof(ch->label), "%s", label);
    snprintf(ch->exec, sizeof(ch->exec), "%s", exec);
    FpApply(p);
}

static Boolean
FpMatches(const char *name, const char *want)
{
    size_t n = strlen(want);
    const char *s;

    if (n == 0)
        return True;
    for (s = name; *s; s++)
        if (strncasecmp(s, want, n) == 0)
            return True;
    return False;
}

static void
FpFilter(const char *want)
{
    XmString *items;
    int       i, n = 0;
    Widget    list = XmSelectionBoxGetChild(fpChooser, XmDIALOG_LIST);

    items = (XmString *) XtMalloc((fpNOrder ? fpNOrder : 1) * sizeof(XmString));
    fpFirstShown = -1;
    for (i = 0; i < fpNOrder; i++)
        if (FpMatches(fpAppName[fpOrder[i]], want))
        {
            if (fpFirstShown < 0)
                fpFirstShown = fpOrder[i];
            items[n++] = CMPSTR(fpAppName[fpOrder[i]]);
        }
    XmListDeleteAllItems(list);
    XmListAddItemsUnselected(list, items, n, 1);
    for (i = 0; i < n; i++)
        XmStringFree(items[i]);
    XtFree((char *) items);
}

/* Typing in the text field (but not a click in the list, which sets
 * the text to a full name): narrow the list. */
static void
FpFilterCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    char *t = XmTextFieldGetString(w);
    int   i;

    for (i = 0; i < fpNApps; i++)	/* a name chosen from the list */
        if (strcmp(fpAppName[i], t) == 0)
            break;
    if (i == fpNApps)
        FpFilter(FpTrim(t));
    XtFree(t);
}

static void
FpChoose(Panel *p, const char *button, Boolean add)
{
    int       i;
    XmString  s;
    char      title[300];
    FpControl *c = FpControlNamed(button);

    snprintf(fpChooseFor, sizeof(fpChooseFor), "%s", button);
    fpChooseAdd = add;
    FpReadApps();
    if (!fpChooser)
    {
        fpChooser = XmCreateSelectionDialog(style.shell, "frontPanelChoose",
                                            NULL, 0);
        s = CMPSTR(MSG(63, "Application, or a command to run:"));
        XtVaSetValues(fpChooser, XmNselectionLabelString, s, NULL);
        XmStringFree(s);
        s = CMPSTR(MSG(69, "Installed applications:"));
        XtVaSetValues(fpChooser, XmNlistLabelString, s, NULL);
        XmStringFree(s);
        XtAddCallback(fpChooser, XmNokCallback, FpChooserDoneCB, NULL);
        XtAddCallback(fpChooser, XmNcancelCallback, FpChooserDoneCB, NULL);
        XtUnmanageChild(XmSelectionBoxGetChild(fpChooser,
                                               XmDIALOG_HELP_BUTTON));
        XtUnmanageChild(XmSelectionBoxGetChild(fpChooser,
                                               XmDIALOG_APPLY_BUTTON));
        XtAddCallback(XmSelectionBoxGetChild(fpChooser, XmDIALOG_TEXT),
                      XmNvalueChangedCallback, FpFilterCB, NULL);
    }
    if (add)
        snprintf(title, sizeof(title), "%s - %s",
                 MSG(92, "Settings - Add to Drawer"),
                 c ? c->label : button);
    else
        snprintf(title, sizeof(title), "%s",
                 MSG(62, "Settings - Choose Application"));
    XtVaSetValues(XtParent(fpChooser), XmNtitle, title, NULL);

    XtFree((char *) fpOrder);
    fpOrder = (int *) XtMalloc((fpNApps ? fpNApps : 1) * sizeof(int));
    for (i = 0; i < fpNApps; i++)
        fpOrder[i] = i;
    fpNOrder = fpNApps;
    qsort(fpOrder, fpNApps, sizeof(int), FpNameCmp);
    s = CMPSTR("");
    XtVaSetValues(fpChooser, XmNtextString, s, XmNlistVisibleItemCount, 12,
                  NULL);
    XmStringFree(s);
    FpFilter("");
    XtManageChild(fpChooser);
    XmProcessTraversal(XmSelectionBoxGetChild(fpChooser, XmDIALOG_TEXT),
                       XmTRAVERSE_CURRENT);
}

/* Change...: what a button opens (a drawer row changes its button). */
static void
FpChangeCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel      *p = (Panel *) client_data;
    int         row = PanelSelected(p);
    const char *button;

    if (row < 0 || !(button = FpRowButton(p, row)))
        return;
    if (strncmp(p->keys[row], "t:", 2) != 0)
    {
        PanelSetStatus(p, MSG(93,
            "Drawer items: use Add to Drawer and Remove."));
        return;
    }
    FpChoose(p, button, False);
}

/* Add to Drawer...: into the drawer of the selected button (or of the
 * button whose drawer item is selected). */
static void
FpAddCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel      *p = (Panel *) client_data;
    int         row = PanelSelected(p);
    const char *button;

    if (row < 0 || !(button = FpRowButton(p, row)))
    {
        PanelSetStatus(p, MSG(94, "Select a Front Panel button first."));
        return;
    }
    FpChoose(p, button, True);
}

/* Remove: a drawer item (an added one is forgotten, a system one is
 * hidden until Reset). */
static void
FpRemoveCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel  *p = (Panel *) client_data;
    int     row = PanelSelected(p), i;
    const char *key;
    FpItem *it;

    if (row < 0)
        return;
    key = p->keys[row];
    if (key[0] == 'a')
    {
        i = atoi(key + 2);
        if (i < 0 || i >= fpNAdds)
            return;
        memmove(&fpAdds[i], &fpAdds[i + 1], (fpNAdds - i - 1) * sizeof(FpAdd));
        fpNAdds--;
        FpApply(p);
    }
    else if (key[0] == 's' && (it = FpItemNamed(key + 2)) != NULL &&
             fpNDels < FP_MAX)
    {
        snprintf(fpDels[fpNDels].name, 64, "%s", it->name);
        snprintf(fpDels[fpNDels].sub, 64, "%s", it->sub);
        fpNDels++;
        FpApply(p);
    }
    else if (key[0] == 't')
        PanelSetStatus(p, MSG(95,
            "Buttons stay on the panel; Reset undoes a change."));
}

/* Reset: a changed button, or a removed system drawer item. */
static void
FpResetCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p), i;
    const char *key;

    if (row < 0)
        return;
    key = p->keys[row];
    if (key[0] == 'x' && (i = FpDelIndex(key + 2)) >= 0)
    {
        fpDels[i] = fpDels[--fpNDels];
        FpApply(p);
        return;
    }
    if (key[0] != 't')
        return;
    for (i = 0; i < fpNChoices; i++)
        if (strcmp(fpChoices[i].control, key + 2) == 0)
        {
            fpChoices[i] = fpChoices[--fpNChoices];
            (void) PaForget(key + 2);	/* ask again at its next use */
            FpApply(p);
            return;
        }
    if (PaForget(key + 2))		/* answered CDE's own: ask again */
        FpApply(p);
}

/* "Hide automatically": ~/.dt/frontpanel-autohide, read by dtwm when
 * it starts (so it is restarted, as for the other panel changes). */
static void
FpAutoHidePath(char *buf, size_t len)
{
    snprintf(buf, len, "%s/.dt/frontpanel-autohide", style.home);
}

static void
FpAutoHideCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    char path[1100];
    FILE *fp;

    FpAutoHidePath(path, sizeof(path));
    if (XmToggleButtonGadgetGetState(w))
    {
        if ((fp = fopen(path, "w")) != NULL)
            fclose(fp);
    }
    else
        unlink(path);
    _DtWmRestartNoConfirm(style.display,
                          RootWindow(style.display, style.screenNum));
}

/* Position: ~/.dt/frontpanel-position, "top" or "bottom" (missing:
 * where the panel was dragged); read by dtwm when it starts. */
static int
FpPosRead(void)
{
    char  path[1100], word[16] = "";
    FILE *fp;

    snprintf(path, sizeof(path), "%s/.dt/frontpanel-position", style.home);
    if ((fp = fopen(path, "r")) == NULL)
        return 0;
    if (fscanf(fp, "%15s", word) != 1)
        word[0] = '\0';
    fclose(fp);
    return strcmp(word, "top") == 0 ? 2 : strcmp(word, "bottom") == 0 ? 1 : 0;
}

static void
FpPosLabel(Widget b)
{
    char     label[200];
    XmString s;
    int      pos = FpPosRead();

    snprintf(label, sizeof(label), "%s: %s", MSG(135, "Position"),
             pos == 2 ? MSG(136, "Top") :
             pos == 1 ? MSG(137, "Bottom") : MSG(138, "Where I put it"));
    s = CMPSTR(label);
    XtVaSetValues(b, XmNlabelString, s, NULL);
    XmStringFree(s);
}

static void
FpPosCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    char  path[1100];
    FILE *fp;
    int   pos = (FpPosRead() + 1) % 3;	/* where put -> bottom -> top */

    snprintf(path, sizeof(path), "%s/.dt/frontpanel-position", style.home);
    if (pos == 0)
        unlink(path);
    else if ((fp = fopen(path, "w")) != NULL)
    {
        fputs(pos == 2 ? "top\n" : "bottom\n", fp);
        fclose(fp);
    }
    FpPosLabel(w);
    _DtWmRestartNoConfirm(style.display,
                          RootWindow(style.display, style.screenNum));
}

void
popup_frontPanelBB(Widget shell)
{
    if (!fpPanel)
    {
        char path[1100];

        fpPanel = PanelCreate(shell, "frontPanelDialog",
                              MSG(60, "Settings - Front Panel"),
                              MSG(112, "Hide automatically"));
        FpAutoHidePath(path, sizeof(path));
        XmToggleButtonGadgetSetState(fpPanel->toggle,
                                     access(path, F_OK) == 0, False);
        XtAddCallback(fpPanel->toggle, XmNvalueChangedCallback,
                      FpAutoHideCB, NULL);
        fpPanel->refresh = FpRefresh;
        PanelButton(fpPanel, MSG(64, "Change..."), FpChangeCB);
        PanelButton(fpPanel, MSG(88, "Add to Drawer..."), FpAddCB);
        PanelButton(fpPanel, MSG(59, "Remove"), FpRemoveCB);
        PanelButton(fpPanel, MSG(68, "Reset"), FpResetCB);
        FpPosLabel(PanelButton(fpPanel, MSG(135, "Position"), FpPosCB));
        XtAddCallback(fpPanel->list, XmNdefaultActionCallback, FpChangeCB,
                      (XtPointer) fpPanel);
    }
    if (XtIsManaged(fpPanel->dialog))
        FpRefresh(fpPanel);
    else
        XtManageChild(fpPanel->dialog);
    XMapRaised(style.display, XtWindow(XtParent(fpPanel->dialog)));
}


/* ------------------------------------------------------------------ */
/* Session: the options in ~/.dtprofile                               */
/* ------------------------------------------------------------------ */

/*
 * Xsession reads ~/.dtprofile at login.  This panel keeps its settings
 * in a marked block at the end of the file; the rest of the file is
 * left as it is.  A setting the user wrote elsewhere in the file is
 * shown, and overridden by the block when it is changed here (the
 * last assignment wins).
 */

#define SES_BEGIN "# >>> Style Manager > Session (changed there) >>>"
#define SES_END   "# <<< Style Manager > Session <<<"

typedef struct {
    const char *var;
    int         msg;
    const char *label;
    Boolean     onWhenSet;	/* the variable turns something on */
    const char *value;		/* value written to turn it on/off */
} SesOption;

static const SesOption sesOptions[] = {
  { "DT_NO_DBUS",            71, "Start a D-Bus session bus",               False, "1" },
  { "DT_NO_XDG_AUTOSTART",   72, "Run autostart applications",              False, "1" },
  { "DT_NO_TOUCHPAD",        73, "Apply the touchpad settings",             False, "1" },
  { "DT_NO_LOCK_ON_SLEEP",   74, "Lock the screen before suspend",          False, "1" },
  { "DT_NO_COMPOSITOR",      75, "Allow the compositor",                    False, "1" },
  { "DT_NO_SYSTEMD_SESSION", 76, "Start systemd's graphical session",        False, "1" },
  { "DT_ALTWM_NO_PANEL",     77, "Front Panel under other window managers", False, "1" },
  { "DTSOURCEPROFILE",       78, "Read ~/.profile at login",                True,  "true" },
  { "TT_ALLOW_REMOTE",       79, "Allow ToolTalk from other computers",     True,  "1" },
  { "DT_ICE_TCP",            80, "Session manager over TCP (other computers)", True, "1" },
};
#define SES_NOPTIONS ((int) (sizeof(sesOptions) / sizeof(sesOptions[0])))
#define SES_WM SES_NOPTIONS	/* the window manager row */
#define SES_MODERN (SES_NOPTIONS + 1)	/* the applications row */
#define SES_TERM (SES_NOPTIONS + 2)	/* the terminal row (dtterminal) */
#define SES_ICONS (SES_NOPTIONS + 3)	/* CDE's icons for GTK and Qt */
#define SES_GAMES (SES_NOPTIONS + 4)	/* games in gamescope, if installed */
#define SES_PASSWORDS (SES_NOPTIONS + 5)	/* Chromium's saved logins */
#define SES_BRANDING (SES_NOPTIONS + 6)	/* CLDE or classic CDE look */
#define SES_LOGO (SES_NOPTIONS + 7)	/* the startup screen's logo */
#define SES_PICTURE (SES_NOPTIONS + 8)	/* login and lock: logo or clock */

/* The list shows some rows only sometimes (laptop options, games), so
 * each row remembers which setting it is. */
static int sesRowId[SES_NOPTIONS + 16];
static int sesRows;

static Panel *sesPanel = NULL;
static char  *sesValue[SES_NOPTIONS + 1];	/* current value, or NULL */
static Boolean sesInBlock[SES_NOPTIONS + 1];	/* set in our block */

static void
SesFile(char *buf, size_t len)
{
    snprintf(buf, len, "%s/.dtprofile", style.home);
}

static const char *
SesVar(int i)
{
    return i == SES_WM ? "DT_WINDOW_MANAGER" : sesOptions[i].var;
}

/* Value of an assignment "[export ]VAR=value" ("unset VAR" -> ""). */
static Boolean
SesParse(char *line, const char *var, char **value)
{
    char  *t = line + strspn(line, " \t");
    size_t n = strlen(var);

    if (strncmp(t, "unset ", 6) == 0)
    {
        t += 6 + strspn(t + 6, " \t");
        if (strncmp(t, var, n) == 0 && (t[n] == '\0' || t[n] == ' ' ||
                                         t[n] == ';' || t[n] == '\n'))
        {
            *value = NULL;
            return True;
        }
        return False;
    }
    if (strncmp(t, "export ", 7) == 0)
        t += 7 + strspn(t + 7, " \t");
    if (strncmp(t, var, n) != 0 || t[n] != '=')
        return False;
    t += n + 1;
    t[strcspn(t, ";\n")] = '\0';
    if (*t == '"' || *t == '\'')
    {
        char q = *t++;
        char *e = strchr(t, q);

        if (e)
            *e = '\0';
    }
    *value = t;
    return True;
}

static void
SesRead(void)
{
    char  path[1100], line[1024], *v;
    FILE *fp;
    int   i;
    Boolean block = False;

    for (i = 0; i <= SES_NOPTIONS; i++)
    {
        XtFree(sesValue[i]);
        sesValue[i] = NULL;
        sesInBlock[i] = False;
    }
    SesFile(path, sizeof(path));
    if ((fp = fopen(path, "r")) == NULL)
        return;
    while (fgets(line, sizeof(line), fp))
    {
        if (strncmp(line, SES_BEGIN, strlen(SES_BEGIN)) == 0)
            block = True;
        else if (strncmp(line, SES_END, strlen(SES_END)) == 0)
            block = False;
        if (line[strspn(line, " \t")] == '#')
            continue;
        for (i = 0; i <= SES_NOPTIONS; i++)
        {
            char copy[1024];

            snprintf(copy, sizeof(copy), "%s", line);
            if (SesParse(copy, SesVar(i), &v))
            {
                XtFree(sesValue[i]);
                sesValue[i] = (v && *v) ? XtNewString(v) : NULL;
                if (block)
                    sesInBlock[i] = True;
            }
        }
    }
    fclose(fp);
}

static Boolean
SesIsOn(int i)
{
    const SesOption *o = &sesOptions[i];
    Boolean set = sesValue[i] != NULL;

    if (strcmp(o->var, "DTSOURCEPROFILE") == 0)
        set = set && strcmp(sesValue[i], "true") == 0;
    return o->onWhenSet ? set : !set;
}

/* Rewrite ~/.dtprofile with our block at the end. */
static Boolean
SesWrite(void)
{
    char  path[1100], tmp[1120], line[1024];
    FILE *in, *out;
    int   fd, i;
    Boolean block = False, any = False;
    struct stat st;

    SesFile(path, sizeof(path));
    snprintf(tmp, sizeof(tmp), "%s.XXXXXX", path);
    if ((fd = mkstemp(tmp)) < 0 || (out = fdopen(fd, "w")) == NULL)
    {
        if (fd >= 0) { close(fd); unlink(tmp); }
        return False;
    }
    if ((in = fopen(path, "r")) != NULL)
    {
        while (fgets(line, sizeof(line), in))
        {
            if (strncmp(line, SES_BEGIN, strlen(SES_BEGIN)) == 0)
                block = True;
            if (!block)
                fputs(line, out);
            if (strncmp(line, SES_END, strlen(SES_END)) == 0)
                block = False;
        }
        fstat(fileno(in), &st);
        fchmod(fd, st.st_mode & 07777);
        fclose(in);
    }
    else
        fchmod(fd, 0644);

    for (i = 0; i <= SES_NOPTIONS; i++)
        any = any || sesInBlock[i];
    if (any)
    {
        fprintf(out, "%s\n", SES_BEGIN);
        for (i = 0; i <= SES_NOPTIONS; i++)
        {
            if (!sesInBlock[i])
                continue;
            if (sesValue[i])
                fprintf(out, "%s=%s; export %s\n", SesVar(i), sesValue[i],
                        SesVar(i));
            else
                fprintf(out, "unset %s\n", SesVar(i));
        }
        fprintf(out, "%s\n", SES_END);
    }
    if (fclose(out) != 0 || rename(tmp, path) != 0)
    {
        unlink(tmp);
        return False;
    }
    return True;
}

static const char *
SesWmLabel(void)
{
    const char *v = sesValue[SES_WM];

    if (!v)
        return MSG(82, "automatic (xfwm4 when installed)");
    if (strcmp(v, "dtwm") == 0)
        return MSG(83, "dtwm (CDE)");
    if (strcmp(v, "xfwm4") == 0)
        return MSG(84, "xfwm4 (Xfce)");
    if (strcmp(v, "kwin_x11") == 0)
        return MSG(400, "KWin (KDE)");
    if (strcmp(v, "i3") == 0)
        return MSG(401, "i3 (tiling)");
    return v;
}

/*
 * "Applications": CDE's own, Xfce's or KDE's.  ~/.dt/modern-apps holds
 * "xfce" or "kde" (an empty file, from older versions, means Xfce),
 * and ~/.dt/types/clanker-modern.dt points the Text Editor, Terminal
 * and Home Folder actions at dtmodernapp, which runs that desktop's
 * application when it is installed and the original CDE action
 * otherwise.  Only the sets with an application installed are offered.
 */
#define APPS_CDE  0
#define APPS_XFCE 1
#define APPS_KDE  2
#define APPS_N    3
static const char *appsWord[APPS_N] = { "", "xfce", "kde" };
static const char *appsProgs[APPS_N] = {
    "", "thunar mousepad xfce4-terminal", "dolphin kate kwrite konsole" };
static void
ModernPath(char *buf, size_t len, const char *rel)
{
    snprintf(buf, len, "%s/.dt/%s", style.home, rel);
}

static Boolean TermInstalled(const char *prog);

static int
ModernRead(void)
{
    char  path[1100], word[16];
    FILE *fp;

    ModernPath(path, sizeof(path), "modern-apps");
    if ((fp = fopen(path, "r")) == NULL)
        return APPS_CDE;
    word[0] = '\0';
    if (fscanf(fp, "%15s", word) != 1)
        word[0] = '\0';
    fclose(fp);
    return strcmp(word, "kde") == 0 ? APPS_KDE : APPS_XFCE;
}

/* Is any application of set "which" installed? */
static Boolean
ModernInstalled(int which)
{
    char  progs[100], *p, *save = NULL;
    Boolean any = False;

    if (which == APPS_CDE)
        return True;
    snprintf(progs, sizeof(progs), "%s", appsProgs[which]);
    for (p = strtok_r(progs, " ", &save); p && !any;
         p = strtok_r(NULL, " ", &save))
        any = TermInstalled(p);
    return any;
}

static const char *
ModernLabel(int which)
{
    switch (which)
    {
    case APPS_XFCE:
        return MSG(127, "Xfce (Thunar, Mousepad, Xfce Terminal, and modern mail, calendar, calculator)");
    case APPS_KDE:
        return MSG(128, "KDE (Dolphin, Kate, Konsole, KMail, KOrganizer, KCalc)");
    }
    if (!ModernInstalled(APPS_XFCE) && !ModernInstalled(APPS_KDE))
        return MSG(129, "CDE's own (install Xfce or KDE applications "
                        "for more choices)");
    return MSG(130, "CDE's own");
}

static Boolean
ModernSet(int which)
{
    Boolean on = (which != APPS_CDE);
    char  flag[1100], types[1100], dir[1100];
    FILE *fp;
    static char *reload[] = { "dtaction", "ReloadActions", NULL };

    ModernPath(flag, sizeof(flag), "modern-apps");
    ModernPath(types, sizeof(types), "types/clanker-modern.dt");
    if (!on)
    {
        unlink(flag);
        unlink(types);
    }
    else
    {
        ModernPath(dir, sizeof(dir), "types");
        (void) mkdir(dir, 0755);
        if ((fp = fopen(types, "w")) == NULL)
            return False;
        fprintf(fp,
            "# Written by Settings > Session (\"Applications\").\n"
            "# dtmodernapp runs the Xfce or KDE application if it is\n"
            "# installed, else the original CDE action.\n\n"
            "ACTION TextEditor\n{\n  LABEL\t\tText Editor\n"
            "  ICON\t\tDtpenpd\n  TYPE\t\tCOMMAND\n"
            "  WINDOW_TYPE\tNO_STDIO\n"
            "  EXEC_STRING\tdtmodernapp editor %%Args%%\n}\n\n"
            "ACTION Terminal\n{\n  LABEL\t\tTerminal\n"
            "  ICON\t\tDtterm\n  TYPE\t\tCOMMAND\n"
            "  WINDOW_TYPE\tNO_STDIO\n"
            "  EXEC_STRING\tdtmodernapp term\n}\n\n"
            "ACTION DtfileHome\n{\n  LABEL\t\tFile Manager - Home\n"
            "  ICON\t\tFphome\n  ARG_COUNT\t0\n  TYPE\t\tCOMMAND\n"
            "  WINDOW_TYPE\tNO_STDIO\n"
            "  EXEC_STRING\tdtmodernapp files\n}\n\n"
            /* the CDE programs that have aged the most: the modern
             * ones when installed (dtmodernapp runs CDE's otherwise) */
            "ACTION Dtmail\n{\n  LABEL\t\tMail\n"
            "  ICON\t\tDtMail\n  TYPE\t\tCOMMAND\n"
            "  WINDOW_TYPE\tNO_STDIO\n"
            "  EXEC_STRING\tdtmodernapp mail\n}\n\n"
            "ACTION Dtcm\n{\n  LABEL\t\tCalendar\n"
            "  ICON\t\tDtCM\n  TYPE\t\tCOMMAND\n"
            "  WINDOW_TYPE\tNO_STDIO\n"
            "  EXEC_STRING\tdtmodernapp calendar\n}\n\n"
            "ACTION Dtcalc\n{\n  LABEL\t\tCalculator\n"
            "  ICON\t\tDtcalc\n  TYPE\t\tCOMMAND\n"
            "  WINDOW_TYPE\tNO_STDIO\n"
            "  EXEC_STRING\tdtmodernapp calc\n}\n\n"
            "ACTION DtPrintManager\n{\n  LABEL\t\tPrinters\n"
            "  ICON\t\tFpprnt\n  TYPE\t\tCOMMAND\n"
            "  WINDOW_TYPE\tNO_STDIO\n"
            "  EXEC_STRING\tdtmodernapp printers\n}\n");
        if (fclose(fp) != 0)
            return False;
        if ((fp = fopen(flag, "w")) == NULL)
            return False;
        fprintf(fp, "%s\n", appsWord[which]);
        if (fclose(fp) != 0)
            return False;
        /* the CDE colors for them */
        if (pCurrentPalette)
            ExtThemeGenerate(pCurrentPalette);
    }
    ExtThemeLive();		/* start or stop live GTK theming */
    /* Panel, File Manager and others pick up the new actions. */
    (void) SysCmdRun(reload, NULL, 30, NULL, NULL);
    return True;
}

/* The terminal dtterminal runs: the first word of ~/.dt/terminal
 * ("auto" when missing): auto, kitty, ghostty, konsole or dtterm. */
static const char *termChoices[] = { "auto", "kitty", "ghostty", "konsole",
                                     "dtterm" };
#define TERM_NCHOICES 5
#define TERM_DTTERM   4	/* always there */

static Boolean
TermInstalled(const char *prog)
{
    char  *path, *p, *dir;
    char   full[1100];
    Boolean found = False;

    if ((path = getenv("PATH")) == NULL)
        return False;
    p = XtNewString(path);
    for (dir = strtok(p, ":"); dir && !found; dir = strtok(NULL, ":"))
    {
        snprintf(full, sizeof(full), "%s/%s", dir, prog);
        found = access(full, X_OK) == 0;
    }
    XtFree(p);
    return found;
}

static int
TermRead(void)
{
    char  path[1100], word[32];
    FILE *fp;
    int   i;

    ModernPath(path, sizeof(path), "terminal");
    if ((fp = fopen(path, "r")) == NULL)
        return 0;
    word[0] = '\0';
    if (fscanf(fp, "%31s", word) != 1)
        word[0] = '\0';
    fclose(fp);
    for (i = 1; i < TERM_NCHOICES; i++)
        if (strcmp(word, termChoices[i]) == 0)
            return i;
    return 0;
}

static Boolean
TermWrite(int choice)
{
    char  path[1100];
    FILE *fp;

    ModernPath(path, sizeof(path), "terminal");
    if (choice == 0)
        return unlink(path) == 0 || errno == ENOENT;
    if ((fp = fopen(path, "w")) == NULL)
        return False;
    fprintf(fp, "%s\n", termChoices[choice]);
    return fclose(fp) == 0;
}

static const char *
TermLabel(int choice)
{
    static char buf[200];

    switch (choice)
    {
    case 1: return "kitty";
    case 2: return "Ghostty";
    case 3: return "Konsole";
    case 4: return "dtterm";
    }
    {
        /* dtterminal keeps dtterm under 768 MB of memory */
        FILE *fp = fopen("/proc/meminfo", "r");
        long  kb = 0;

        if (fp)
        {
            if (fscanf(fp, "MemTotal: %ld", &kb) != 1)
                kb = 0;
            fclose(fp);
        }
        if (kb > 0 && kb < 786432)
        {
            snprintf(buf, sizeof(buf), "%s (dtterm)", MSG(123, "Automatic"));
            return buf;
        }
    }
    snprintf(buf, sizeof(buf), "%s (%s)", MSG(123, "Automatic"),
             TermInstalled("kitty") ? "kitty" :
             TermInstalled("ghostty") ? "Ghostty" :
             TermInstalled("konsole") ? "Konsole" : "dtterm");
    return buf;
}

/* Settings > Session > Icons: ~/.dt/icon-theme names "CDE", the theme
 * dticontheme makes from CDE's icons; dtxsettings gives it to GTK and
 * Qt applications, and the application menu prefers it. */
static Boolean
IconsCDE(void)
{
    char path[1100];

    ModernPath(path, sizeof(path), "icon-theme");
    return access(path, F_OK) == 0;
}

static void
IconsDone(int rc, char *output, XtPointer data)
{
    char *argv[] = { "dtxsettings", "reload", NULL };

    (void) SysCmdRun(argv, NULL, 10, NULL, NULL);
}

static Boolean
IconsSet(Boolean on)
{
    char  path[1100];
    FILE *fp;
    char *argv[] = { "dticontheme", NULL };

    ModernPath(path, sizeof(path), "icon-theme");
    if (!on)
    {
        if (unlink(path) != 0 && errno != ENOENT)
            return False;
        IconsDone(0, NULL, NULL);
        return True;
    }
    if ((fp = fopen(path, "w")) == NULL)
        return False;
    fputs("CDE\n", fp);
    if (fclose(fp) != 0)
        return False;
    /* make (or refresh) the theme, then tell GTK and Qt */
    if (!SysCmdRun(argv, NULL, 120, IconsDone, NULL))
        IconsDone(0, NULL, NULL);
    return True;
}

/* Settings > Session > Games: the application menu starts games
 * through dtgamescope (~/.dt/gamescope). */
static Boolean
GamescopeOn(void)
{
    char path[1100];

    ModernPath(path, sizeof(path), "gamescope");
    return access(path, F_OK) == 0;
}

static Boolean
GamescopeSet(Boolean on)
{
    char  path[1100];
    FILE *fp;

    ModernPath(path, sizeof(path), "gamescope");
    if (!on)
        return unlink(path) == 0 || errno == ENOENT;
    if ((fp = fopen(path, "w")) == NULL)
        return False;
    return fclose(fp) == 0;
}

/* Laptop settings (Settings > Behavior): hidden unless turned on.  The
 * Front Panel file that adds the brightness controls is also the
 * setting itself, so the Mouse and Session settings ask the same. */
static Boolean
LaptopOn(void)
{
    return LaptopSettingsShown();
}

static Boolean
SesLaptopOnly(int i)
{
    return strcmp(sesOptions[i].var, "DT_NO_LOCK_ON_SLEEP") == 0 ||
           strcmp(sesOptions[i].var, "DT_NO_TOUCHPAD") == 0;
}

static void
SesAddRow(Panel *p, const char *label, const char *key, int id)
{
    PanelAddItem(p, (char *) label, (char *) key, "");
    if (sesRows < (int) XtNumber(sesRowId))
        sesRowId[sesRows++] = id;
}

/* A line between groups of rows (id -1: nothing to change). */
static void
SesAddSeparator(Panel *p)
{
    PanelAddSeparator(p);
    if (sesRows < (int) XtNumber(sesRowId))
        sesRowId[sesRows++] = -1;
}

static void
SesRefresh(Panel *p)
{
    char label[300];
    int  i;

    SesRead();
    PanelClearItems(p);
    sesRows = 0;
    for (i = 0; i < SES_NOPTIONS; i++)
    {
        if (SesLaptopOnly(i) && !LaptopOn())
            continue;
        snprintf(label, sizeof(label), "[%s] %s", SesIsOn(i) ? "x" : " ",
                 MSG(sesOptions[i].msg, (char *) sesOptions[i].label));
        SesAddRow(p, label, sesOptions[i].var, i);
    }
    SesAddSeparator(p);
    snprintf(label, sizeof(label), "%s: %s",
             MSG(81, "Window manager"), SesWmLabel());
    SesAddRow(p, label, "DT_WINDOW_MANAGER", SES_WM);
    snprintf(label, sizeof(label), "%s: %s",
             MSG(126, "Applications (file manager, editor, terminal)"),
             ModernLabel(ModernRead()));
    SesAddRow(p, label, "modern-apps", SES_MODERN);
    snprintf(label, sizeof(label), "%s: %s",
             MSG(124, "Terminal (kitty, Ghostty and Konsole in the CDE colors)"),
             TermLabel(TermRead()));
    SesAddRow(p, label, "terminal", SES_TERM);
    snprintf(label, sizeof(label), "%s: %s", MSG(139, "Icons"),
             IconsCDE() ? MSG(140, "CDE's, in every application") :
                          MSG(141, "your icon theme's"));
    SesAddRow(p, label, "icon-theme", SES_ICONS);
    SesAddSeparator(p);
    if (TermInstalled("gamescope"))
    {
        snprintf(label, sizeof(label), "%s: %s", MSG(131, "Games"),
                 GamescopeOn() ? MSG(132, "in Gamescope, at the monitor's "
                                     "size and refresh rate")
                               : MSG(133, "in their own windows"));
        SesAddRow(p, label, "gamescope", SES_GAMES);
    }
    snprintf(label, sizeof(label), "%s: %s",
             MSG(311, "Saved logins of browsers and Electron programs"),
             PasswordsLabel());
    SesAddRow(p, label, "password-store", SES_PASSWORDS);
    snprintf(label, sizeof(label), "%s: %s", MSG(321, "Name and logo"),
             BrandingLabel());
    SesAddRow(p, label, "branding", SES_BRANDING);
    snprintf(label, sizeof(label), "%s: %s", MSG(338, "Startup logo"),
             LogoLabel());
    SesAddRow(p, label, "startup-logo", SES_LOGO);
    snprintf(label, sizeof(label), "%s: %s",
             MSG(340, "Login and lock screen picture"), PictureLabel());
    SesAddRow(p, label, "login-picture", SES_PICTURE);
    PanelSeparatorsDone(p);
    PanelBusy(p, False);
    PanelSetStatus(p, MSG(85,
        "Session options in ~/.dtprofile (used at the next login):"));
}

static void
SesSet(int i, const char *value)
{
    XtFree(sesValue[i]);
    sesValue[i] = value ? XtNewString(value) : NULL;
    sesInBlock[i] = True;
}

static void
SesToggleCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    pos = PanelSelected(p);
    int    row;

    if (pos < 0 || pos >= sesRows)
        return;
    row = sesRowId[pos];
    if (row < 0)			/* a separator */
        return;
    if (row == SES_PASSWORDS)
    {
        PasswordsChoose();
        return;
    }
    if (row == SES_LOGO)
    {
        LogoChoose();
        return;
    }
    if (row == SES_PICTURE)
    {
        PictureChoose();
        return;
    }
    if (row == SES_BRANDING)
    {
        BrandingChoose();
        return;
    }
    if (row == SES_TERM)
    {
        /* automatic -> kitty -> ghostty -> konsole -> dtterm, the
         * installed ones */
        int c = TermRead(), n;

        for (n = 0; n < TERM_NCHOICES; n++)
        {
            c = (c + 1) % TERM_NCHOICES;
            if (c == 0 || c == TERM_DTTERM || TermInstalled(termChoices[c]))
                break;
        }
        if (!TermWrite(c))
            ErrDialog(MSG(125, "The terminal could not be changed."),
                      style.shell);
        SesRefresh(p);
        XmListSelectPos(p->list, pos + 1, False);
        return;
    }
    if (row == SES_ICONS)
    {
        if (!IconsSet(!IconsCDE()))
            ErrDialog(MSG(134, "The setting could not be changed."),
                      style.shell);
        SesRefresh(p);
        XmListSelectPos(p->list, pos + 1, False);
        return;
    }
    if (row == SES_GAMES)
    {
        if (!GamescopeSet(!GamescopeOn()))
            ErrDialog(MSG(134, "The setting could not be changed."),
                      style.shell);
        SesRefresh(p);
        XmListSelectPos(p->list, pos + 1, False);
        return;
    }
    if (row == SES_MODERN)
    {
        /* CDE -> Xfce -> KDE, the installed ones */
        int c = ModernRead(), k;

        for (k = 0; k < APPS_N; k++)
        {
            c = (c + 1) % APPS_N;
            if (ModernInstalled(c))
                break;
        }
        if (!ModernSet(c))
            ErrDialog(MSG(108, "The applications could not be changed."),
                      style.shell);
        SesRefresh(p);
        XmListSelectPos(p->list, pos + 1, False);
        return;
    }
    SesRead();
    if (row == SES_WM)
    {
        /* automatic -> dtwm -> xfwm4 -> KWin -> i3 -> automatic,
         * skipping the window managers that are not installed */
        static const char *wms[] = { NULL, "dtwm", "xfwm4", "kwin_x11",
                                     "i3" };
        const int nwm = sizeof(wms) / sizeof(wms[0]);
        const char *v = sesValue[SES_WM];
        int k, cur = 0;

        for (k = 1; k < nwm; k++)
            if (v && strcmp(v, wms[k]) == 0)
                cur = k;
        for (k = (cur + 1) % nwm; k > 1 && !TermInstalled(wms[k]);
             k = (k + 1) % nwm)
            ;
        SesSet(SES_WM, wms[k]);
    }
    else
    {
        const SesOption *o = &sesOptions[row];
        Boolean on = !SesIsOn(row);

        SesSet(row, on == o->onWhenSet ? o->value : NULL);
    }
    if (!SesWrite())
        ErrDialog(MSG(86, "~/.dtprofile could not be changed."), style.shell);
    SesRefresh(p);
    XmListSelectPos(p->list, pos + 1, False);
}

void
popup_sessionBB(Widget shell)
{
    if (!sesPanel)
    {
        sesPanel = PanelCreate(shell, "sessionDialog",
                               MSG(70, "Settings - Session"), NULL);
        sesPanel->refresh = SesRefresh;
        XtVaSetValues(sesPanel->list,
                      XmNvisibleItemCount, SES_NOPTIONS + 11, NULL);
        PanelButton(sesPanel, MSG(87, "Change"), SesToggleCB);
        XtAddCallback(sesPanel->list, XmNdefaultActionCallback, SesToggleCB,
                      (XtPointer) sesPanel);
    }
    if (XtIsManaged(sesPanel->dialog))
        SesRefresh(sesPanel);
    else
        XtManageChild(sesPanel->dialog);
    XMapRaised(style.display, XtWindow(XtParent(sesPanel->dialog)));
}


/* ------------------------------------------------------------------ */
/* Behavior: turn this desktop's newer conveniences on and off         */
/* ------------------------------------------------------------------ */

/*
 * Each setting is a file in ~/.dt/behavior, read by the program it
 * changes (dtfile, dtrunapp, dtpkgfind): an "-off" file turns a default
 * off, other files turn something on.  The two key settings are
 * resources as well, applied at once to applications started from now
 * on (and kept by the session).  Laptop settings use the Front Panel
 * file that adds the brightness controls (Laptop.c).
 */

typedef struct {
    const char *file;		/* in ~/.dt/behavior */
    Boolean     onWhenSet;	/* the file turns it on (else off) */
    int         msg;
    const char *label;
} BehOption;

static const BehOption behOptions[] = {
  { "fm-search-off",    False, 291, "File Manager: search box in every window" },
  { "fm-previews-off",  False, 292, "File Manager: pictures and application icons as previews" },
  { "fm-keys-off",      False, 293, "File Manager: type to jump, Backspace for the parent folder, Home/End" },
  { "appdrop-off",      False, 294, "Application Manager: dropping a program on it adds it" },
  { "run-apps-off",     False, 295, "Double-click runs AppImages and installs Flatpak files" },
  { "pkgfind-terminal", True,  296, "No application for a file: search in a terminal, even with a software store" },
  { "text-keys-off",    False, 297, "Text fields: Ctrl+A, Ctrl+C/X/V, Ctrl+Backspace (applications started afterwards)" },
  { "xterm-keys-off",   False, 298, "Terminal: Home, End and Ctrl+arrows reach the program, as in xterm (new terminals)" },
};
#define BEH_N ((int) XtNumber(behOptions))
#define BEH_LAPTOP BEH_N	/* the last row */

static Panel *behPanel = NULL;

static void
BehPath(char *buf, size_t len, const char *file)
{
    snprintf(buf, len, "%s/.dt/behavior/%s", style.home, file);
}

static Boolean
BehIsOn(int i)
{
    char path[1100];
    Boolean set;

    BehPath(path, sizeof(path), behOptions[i].file);
    set = access(path, F_OK) == 0;
    return set == behOptions[i].onWhenSet;
}

/* The resources behind the two key settings. */
static void
BehApplyResources(int i, Boolean on)
{
    const char *res = NULL;

    /* the same resources as sys.resources, which they replace */
    if (strcmp(behOptions[i].file, "text-keys-off") == 0)
        res = on ?
            "*XmText*Translations: #override\\n"
            "Ctrl<Key>u:delete-to-start-of-line()\\nCtrl<Key>k:delete-to-end-of-line()\\n"
            "Ctrl<Key>a:select-all()\\nCtrl<Key>c:copy-clipboard()\\n"
            "Ctrl<Key>x:cut-clipboard()\\nCtrl<Key>v:paste-clipboard()\\n"
            "Ctrl<Key>osfBackSpace:delete-previous-word()\\n"
            "Ctrl<Key>osfDelete:delete-next-word()\\n"
            "Ctrl<Key>e:end-of-line()\\nCtrl<Key>p:process-up()\\n"
            "Ctrl<Key>b:backward-character()\\nCtrl<Key>n:process-down()\\n"
            "Ctrl<Key>f:forward-character()\n"
            "*XmTextField*Translations: #override\\n"
            "Ctrl<Key>u:delete-to-start-of-line()\\nCtrl<Key>k:delete-to-end-of-line()\\n"
            "Ctrl<Key>a:select-all()\\nCtrl<Key>c:copy-clipboard()\\n"
            "Ctrl<Key>x:cut-clipboard()\\nCtrl<Key>v:paste-clipboard()\\n"
            "Ctrl<Key>osfBackSpace:delete-previous-word()\\n"
            "Ctrl<Key>osfDelete:delete-next-word()\\n"
            "Ctrl<Key>e:end-of-line()\\nCtrl<Key>b:backward-character()\\n"
            "Ctrl<Key>f:forward-character()\n" :
            /* CDE's classic emacs keys only */
            "*XmText*Translations: #override\\n"
            "Ctrl<Key>u:delete-to-start-of-line()\\nCtrl<Key>k:delete-to-end-of-line()\\n"
            "Ctrl<Key>a:beginning-of-line()\\nCtrl<Key>e:end-of-line()\\n"
            "Ctrl<Key>p:process-up()\\nCtrl<Key>b:backward-character()\\n"
            "Ctrl<Key>n:process-down()\\nCtrl<Key>f:forward-character()\n"
            "*XmTextField*Translations: #override\\n"
            "Ctrl<Key>u:delete-to-start-of-line()\\nCtrl<Key>k:delete-to-end-of-line()\\n"
            "Ctrl<Key>a:beginning-of-line()\\nCtrl<Key>e:end-of-line()\\n"
            "Ctrl<Key>b:backward-character()\\nCtrl<Key>f:forward-character()\n";
    else if (strcmp(behOptions[i].file, "xterm-keys-off") == 0)
        res = on ?
            "*DtTerm.translations: #augment <Key>osfLeft: move-cursor(backward)\n" :
            /* CDE's classic keys: Home/End scroll the window */
            "*DtTerm.translations: #override :<Key>osfBeginLine: beginning-of-buffer()\\n"
            "<Key>Home: beginning-of-buffer()\\n"
            ":<Key>osfEndLine: end-of-buffer()\\n<Key>End: end-of-buffer()\\n"
            "Ctrl<Key>osfLeft: move-cursor(backward)\\n"
            "Ctrl<Key>osfRight: move-cursor(forward)\\n"
            "Ctrl<Key>osfUp: move-cursor(up)\\nCtrl<Key>osfDown: move-cursor(down)\\n"
            "Mod1<Key>osfLeft: move-cursor(backward)\\n"
            "Mod1<Key>osfRight: move-cursor(forward)\\n"
            "Ctrl<Key>osfDelete: vt-edit-key(delete)\n";
    if (res)
        _DtAddToResource(style.display, (char *) res);
}

static Boolean
BehSet(int i, Boolean on)
{
    char path[1100], dir[1100];
    Boolean want_file = (on == behOptions[i].onWhenSet);
    FILE *fp;

    BehPath(path, sizeof(path), behOptions[i].file);
    if (!want_file)
    {
        if (unlink(path) != 0 && errno != ENOENT)
            return False;
    }
    else
    {
        snprintf(dir, sizeof(dir), "%s/.dt/behavior", style.home);
        mkdir(dir, 0755);
        if ((fp = fopen(path, "w")) == NULL || fclose(fp) != 0)
            return False;
    }
    BehApplyResources(i, on);
    return True;
}

static void
BehRefresh(Panel *p)
{
    char label[300];
    int  i;

    PanelClearItems(p);
    for (i = 0; i < BEH_N; i++)
    {
        snprintf(label, sizeof(label), "[%s] %s", BehIsOn(i) ? "x" : " ",
                 MSG(behOptions[i].msg, (char *) behOptions[i].label));
        PanelAddItem(p, label, (char *) behOptions[i].file, "");
    }
    snprintf(label, sizeof(label), "[%s] %s", LaptopSettingsShown() ? "x" : " ",
             MSG(285, "Laptop settings: brightness controls, touchpad, suspend options"));
    PanelAddItem(p, label, "laptop", "");
    PanelBusy(p, False);
    PanelSetStatus(p, MSG(299,
        "Behavior (each change applies to windows opened afterwards):"));
}

static void
BehToggleCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p);
    Boolean ok;

    if (row < 0 || row > BEH_LAPTOP)
        return;
    if (row == BEH_LAPTOP)
        ok = LaptopSettingsShow(!LaptopSettingsShown());
    else
        ok = BehSet(row, !BehIsOn(row));
    if (!ok)
        ErrDialog(MSG(134, "The setting could not be changed."), style.shell);
    BehRefresh(p);
    XmListSelectPos(p->list, row + 1, False);
}

void
popup_behaviorBB(Widget shell)
{
    if (!behPanel)
    {
        behPanel = PanelCreate(shell, "behaviorDialog",
                               MSG(300, "Settings - Behavior"), NULL);
        behPanel->refresh = BehRefresh;
        XtVaSetValues(behPanel->list, XmNvisibleItemCount, BEH_N + 1, NULL);
        PanelButton(behPanel, MSG(87, "Change"), BehToggleCB);
        XtAddCallback(behPanel->list, XmNdefaultActionCallback, BehToggleCB,
                      (XtPointer) behPanel);
    }
    if (XtIsManaged(behPanel->dialog))
        BehRefresh(behPanel);
    else
        XtManageChild(behPanel->dialog);
    XMapRaised(style.display, XtWindow(XtParent(behPanel->dialog)));
}

/* ------------------------------------------------------------------ */
/* Accessibility: keyboard (XKB AccessX), pointer size, keyboard      */
/* ------------------------------------------------------------------ */

/*
 * The settings are kept in ~/.dt/accessibility and applied at once;
 * dtaccess applies them again at each login (Access.c).
 */

static const struct {
    int         msg;
    const char *label;
} accLabels[ACC_COUNT] = {
    {  97, "Sticky keys: Shift, Ctrl and Alt stay pressed until the next key" },
    {  98, "Slow keys: a key counts only when held for a moment" },
    {  99, "Bounce keys: ignore a key pressed again right away" },
    { 100, "Mouse keys: move the pointer with the numeric keypad" },
    { 101, "Turn these on and off from the keyboard (Shift five times)" },
    { 102, "Large mouse pointer (applications started afterwards)" },
    { 103, "Show the on-screen keyboard at login" },
    { 109, "Larger controls for touch (applications started afterwards)" },
};

static Panel *accPanel = NULL;
static int    accOn[ACC_COUNT];

static void
AccRefresh(Panel *p)
{
    char label[300];
    int  i;

    AccessRead(style.home, accOn);
    PanelClearItems(p);
    for (i = 0; i < ACC_COUNT; i++)
    {
        snprintf(label, sizeof(label), "[%s] %s", accOn[i] ? "x" : " ",
                 MSG(accLabels[i].msg, (char *) accLabels[i].label));
        PanelAddItem(p, label, AccessKeys[i], "");
    }
    PanelBusy(p, False);
    PanelSetStatus(p, MSG(104,
        "Accessibility (high-contrast colors: Color > HighContrast or HighContrastLight):"));
}

static void
AccToggleCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p);

    if (row < 0 || row >= ACC_COUNT)
        return;
    AccessRead(style.home, accOn);
    accOn[row] = !accOn[row];
    if (!AccessWrite(style.home, accOn))
        ErrDialog(MSG(105, "The accessibility settings could not be saved."),
                  style.shell);
    AccessApply(style.display, accOn);
    AccRefresh(p);
    XmListSelectPos(p->list, row + 1, False);
}

/* The on-screen keyboard, now (dtkeyboard shows or hides it). */
static void
AccKeyboardCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    /* detached: the keyboard outlives this dialog */
    static char *argv[] = { "sh", "-c",
        "dtkeyboard </dev/null >/dev/null 2>&1 &", NULL };

    (void) SysCmdRun(argv, NULL, 0, NULL, NULL);
}

void
popup_accessBB(Widget shell)
{
    if (!accPanel)
    {
        accPanel = PanelCreate(shell, "accessDialog",
                               MSG(96, "Settings - Accessibility"), NULL);
        accPanel->refresh = AccRefresh;
        XtVaSetValues(accPanel->list, XmNvisibleItemCount, ACC_COUNT, NULL);
        PanelButton(accPanel, MSG(87, "Change"), AccToggleCB);
        PanelButton(accPanel, MSG(106, "On-Screen Keyboard"), AccKeyboardCB);
        XtAddCallback(accPanel->list, XmNdefaultActionCallback, AccToggleCB,
                      (XtPointer) accPanel);
    }
    if (XtIsManaged(accPanel->dialog))
        AccRefresh(accPanel);
    else
        XtManageChild(accPanel->dialog);
    XMapRaised(style.display, XtWindow(XtParent(accPanel->dialog)));
}


/* ------------------------------------------------------------------ */
/* Shortcuts: keyboard shortcuts that run commands                    */
/* ------------------------------------------------------------------ */

/*
 * Kept in ~/.dt/shortcuts.dtwmrc, which sys.dtwmrc includes: a
 * "Keys DtKeyBindings" block (dtwm adds it to its own bindings), with a
 * "#@ LABEL<TAB>COMMAND" comment before each binding so the list can be
 * shown again.  dtwm is restarted to apply changes.  Under xfwm4,
 * dtwm -panelonly still takes these keys.
 */

#define SC_MAX 64

typedef struct {
    char label[64];		/* "Ctrl+Alt+T" */
    char spec[96];		/* "Ctrl Alt<Key>t" */
    char cmd[512];
} Shortcut;

static Panel   *scPanel = NULL;
static Shortcut scList[SC_MAX];
static int      scN;
static Widget   scDialog = NULL, scKeyField, scCmdField;
static char     scNewLabel[64], scNewSpec[96];

static void
ScPath(char *buf, size_t len)
{
    snprintf(buf, len, "%s/.dt/shortcuts.dtwmrc", style.home);
}

static void
ScRead(void)
{
    char  path[1100], line[1024], *tab;
    FILE *fp;

    scN = 0;
    ScPath(path, sizeof(path));
    if ((fp = fopen(path, "r")) == NULL)
        return;
    while (fgets(line, sizeof(line), fp) && scN < SC_MAX)
    {
        line[strcspn(line, "\r\n")] = '\0';
        if (strncmp(line, "#@ ", 3) != 0 || !(tab = strchr(line + 3, '\t')))
            continue;
        *tab = '\0';
        snprintf(scList[scN].label, sizeof(scList[scN].label), "%s",
                 line + 3);
        snprintf(scList[scN].cmd, sizeof(scList[scN].cmd), "%s", tab + 1);
        /* the spec is on the next line: "    SPEC root|... f.exec ..." */
        if (fgets(line, sizeof(line), fp))
        {
            char *s = line, *e;

            while (*s == ' ' || *s == '\t')
                s++;
            e = strstr(s, "\troot|icon|window");
            if (e && e - s < (int) sizeof(scList[scN].spec))
            {
                snprintf(scList[scN].spec, sizeof(scList[scN].spec), "%.*s",
                         (int) (e - s), s);
                scN++;
            }
        }
    }
    fclose(fp);
}

/* An existing ~/.dt/dtwmrc (a user copy of sys.dtwmrc) needs the
 * include too. */
static void
ScIncludeInUserRc(void)
{
    char  path[1100], line[1024];
    FILE *fp;
    Boolean has = False;

    snprintf(path, sizeof(path), "%s/.dt/dtwmrc", style.home);
    if ((fp = fopen(path, "r")) == NULL)
        return;
    while (fgets(line, sizeof(line), fp))
        if (strstr(line, "shortcuts.dtwmrc"))
            has = True;
    fclose(fp);
    if (!has && (fp = fopen(path, "a")) != NULL)
    {
        fprintf(fp, "\n# Settings > Shortcuts\ninclude\n{\n"
                    "    ~/.dt/shortcuts.dtwmrc\n}\n");
        fclose(fp);
    }
}

static Boolean
ScWrite(void)
{
    char  path[1100], tmp[1200];
    FILE *fp;
    int   i, fd;

    ScPath(path, sizeof(path));
    snprintf(tmp, sizeof(tmp), "%s.XXXXXX", path);
    if ((fd = mkstemp(tmp)) < 0)
        return False;
    if ((fp = fdopen(fd, "w")) == NULL)
    {
        close(fd);
        unlink(tmp);
        return False;
    }
    fprintf(fp, "# Keyboard shortcuts, written by Settings > Shortcuts.\n"
                "Keys DtKeyBindings\n{\n");
    for (i = 0; i < scN; i++)
        fprintf(fp, "#@ %s\t%s\n    %s\troot|icon|window\tf.exec \"%s\"\n",
                scList[i].label, scList[i].cmd, scList[i].spec,
                scList[i].cmd);
    fprintf(fp, "}\n");
    if (fclose(fp) != 0 || rename(tmp, path) != 0)
    {
        unlink(tmp);
        return False;
    }
    ScIncludeInUserRc();
    _DtWmRestartNoConfirm(style.display,
                          RootWindow(style.display, style.screenNum));
    return True;
}

static void
ScRefresh(Panel *p)
{
    char label[600];
    int  i;

    ScRead();
    PanelClearItems(p);
    for (i = 0; i < scN; i++)
    {
        snprintf(label, sizeof(label), "%-20s %s", scList[i].label,
                 scList[i].cmd);
        PanelAddItem(p, label, scList[i].label, NULL);
    }
    /* the desktop's own, for reference (sys.dtwmrc) */
    {
        static const char *const builtin[][2] = {
            { "Windows", "Application menu" },
            { "Windows+E", "Home folder" }, { "Windows+R", "Run" },
            { "Windows+T", "Terminal" }, { "Windows+A", "Application Manager" },
            { "Windows+I", "Settings" }, { "Windows+L", "Lock the screen" },
            { "Windows+P", "Displays: extend, mirror, one screen" },
            { "Windows+V", "Clipboard history" },
            { "Windows+S", "Search" },
            { "Windows+Left/Right", "Tile a window to that half" },
            { "Windows+Up/Down", "Maximize / restore" },
            { "Alt+Tab", "Switch windows" }, { "Alt+F2", "Run" },
            { "Alt+Space", "Window menu" },
            { "Print", "Screenshot" }, { "Alt+Print", "Screenshot of a window" },
        };
        size_t k;

        PanelAddItem(p, " ", "", NULL);
        PanelAddItem(p, MSG(284, "Built in (add one of your own with the "
                                 "same keys to change it):"), "", NULL);
        for (k = 0; k < sizeof(builtin) / sizeof(builtin[0]); k++)
        {
            snprintf(label, sizeof(label), "  %-20s %s", builtin[k][0],
                     builtin[k][1]);
            PanelAddItem(p, label, "", NULL);
        }
    }
    PanelSetStatus(p, scN ? MSG(114, "Your keyboard shortcuts "
                                     "(they work in every application):")
                          : MSG(122, "No shortcuts yet: press Add..."));
}

/* A key pressed in the shortcut field becomes the shortcut, e.g.
 * "Ctrl+Alt+T" / "Ctrl Alt<Key>t".  Plain Tab still moves on. */
static void
ScKeyEH(Widget w, XtPointer client, XEvent *ev, Boolean *cont)
{
    KeySym ks;
    char  *name, label[64], spec[96];
    unsigned int st = ev->xkey.state;
    Boolean special;

    if (ev->type != KeyPress)
        return;
    ks = XkbKeycodeToKeysym(XtDisplay(w), ev->xkey.keycode, 0, 0);
    if (ks == NoSymbol || IsModifierKey(ks))
        return;
    if ((ks == XK_Tab || ks == XK_ISO_Left_Tab) &&
        !(st & (ControlMask | Mod1Mask | Mod4Mask)))
        return;				/* keyboard traversal */
    *cont = False;
    if (!(name = XKeysymToString(ks)))
        return;
    special = (ks >= XK_F1 && ks <= XK_F35) || ks == XK_Print ||
              ks == XK_Pause || strncmp(name, "XF86", 4) == 0;
    if (!special && !(st & (ControlMask | Mod1Mask | Mod4Mask)))
    {
        XmTextFieldSetString(w, "");
        scNewSpec[0] = '\0';
        XBell(XtDisplay(w), 0);			/* not a shortcut */
        PanelSetStatus(scPanel, MSG(119, "Press a key with Ctrl, Alt or "
                                         "Super (or a function key)."));
        return;
    }
    snprintf(label, sizeof(label), "%s%s%s%s%s%s",
             (st & ControlMask) ? "Ctrl+" : "", (st & Mod1Mask) ? "Alt+" : "",
             (st & ShiftMask) ? "Shift+" : "", (st & Mod4Mask) ? "Super+" : "",
             strlen(name) == 1 ? "" : "", name);
    if (strlen(name) == 1)		/* "t" -> "T" in the label */
        label[strlen(label) - 1] = toupper((unsigned char) name[0]);
    snprintf(spec, sizeof(spec), "%s%s%s%s<Key>%s",
             (st & ControlMask) ? "Ctrl " : "", (st & Mod1Mask) ? "Alt " : "",
             (st & ShiftMask) ? "Shift " : "", (st & Mod4Mask) ? "Mod4 " : "",
             name);
    snprintf(scNewLabel, sizeof(scNewLabel), "%s", label);
    snprintf(scNewSpec, sizeof(scNewSpec), "%s", spec);
    XmTextFieldSetString(w, label);
    XmTextFieldSetInsertionPosition(w, strlen(label));
}

static void
ScDialogCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    char *cmd;
    int   i;

    if ((intptr_t) client_data == 0)		/* Cancel */
    {
        XtUnmanageChild(scDialog);
        return;
    }
    cmd = XmTextFieldGetString(scCmdField);
    if (!scNewSpec[0])
        PanelSetStatus(scPanel, MSG(119, "Press a key with Ctrl, Alt or "
                                         "Super (or a function key)."));
    /* dtwm reads the command as a quoted string: no quotes, backslashes
     * or line breaks in it */
    else if (!*cmd || strpbrk(cmd, "\"\\\n\t") || strlen(cmd) >= 500)
        PanelSetStatus(scPanel, MSG(120, "Type the command to run."));
    else
    {
        for (i = 0; i < scN; i++)		/* the same keys: replace */
            if (strcmp(scList[i].spec, scNewSpec) == 0)
                break;
        if (i < SC_MAX)
        {
            if (i == scN)
                scN++;
            snprintf(scList[i].label, sizeof(scList[i].label), "%s",
                     scNewLabel);
            snprintf(scList[i].spec, sizeof(scList[i].spec), "%s",
                     scNewSpec);
            snprintf(scList[i].cmd, sizeof(scList[i].cmd), "%s", cmd);
            if (!ScWrite())
                PanelSetStatus(scPanel, MSG(121, "The shortcuts could "
                                                 "not be saved."));
            ScRefresh(scPanel);
        }
        XtUnmanageChild(scDialog);
    }
    XtFree(cmd);
}

static void
ScAddCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    if (!scDialog)
    {
        Widget form, l1, l2, ok, cancel;
        XmString s;

        scDialog = XmCreateFormDialog(style.shell, "shortcutDialog", NULL, 0);
        XtVaSetValues(XtParent(scDialog), XmNtitle,
                      MSG(116, "Settings - Add Shortcut"), NULL);
        form = scDialog;
        XtVaSetValues(form, XmNmarginWidth, 10, XmNmarginHeight, 10, NULL);
        s = CMPSTR(MSG(117, "Shortcut (press the keys here):"));
        l1 = XtVaCreateManagedWidget("keyLabel", xmLabelGadgetClass, form,
                                     XmNlabelString, s,
                                     XmNtopAttachment, XmATTACH_FORM,
                                     XmNleftAttachment, XmATTACH_FORM, NULL);
        XmStringFree(s);
        scKeyField = XtVaCreateManagedWidget("keyField",
                                     xmTextFieldWidgetClass, form,
                                     XmNcolumns, 30,
                                     XmNtopAttachment, XmATTACH_WIDGET,
                                     XmNtopWidget, l1,
                                     XmNleftAttachment, XmATTACH_FORM,
                                     XmNrightAttachment, XmATTACH_FORM, NULL);
        XtAddEventHandler(scKeyField, KeyPressMask, False, ScKeyEH, NULL);
        s = CMPSTR(MSG(118, "Command to run:"));
        l2 = XtVaCreateManagedWidget("cmdLabel", xmLabelGadgetClass, form,
                                     XmNlabelString, s,
                                     XmNtopAttachment, XmATTACH_WIDGET,
                                     XmNtopWidget, scKeyField,
                                     XmNtopOffset, 8,
                                     XmNleftAttachment, XmATTACH_FORM, NULL);
        XmStringFree(s);
        scCmdField = XtVaCreateManagedWidget("cmdField",
                                     xmTextFieldWidgetClass, form,
                                     XmNcolumns, 30,
                                     XmNtopAttachment, XmATTACH_WIDGET,
                                     XmNtopWidget, l2,
                                     XmNleftAttachment, XmATTACH_FORM,
                                     XmNrightAttachment, XmATTACH_FORM, NULL);
        s = CMPSTR((String) _DtOkString);
        ok = XtVaCreateManagedWidget("ok", xmPushButtonGadgetClass, form,
                                     XmNlabelString, s,
                                     XmNtopAttachment, XmATTACH_WIDGET,
                                     XmNtopWidget, scCmdField,
                                     XmNtopOffset, 10,
                                     XmNleftAttachment, XmATTACH_FORM,
                                     XmNbottomAttachment, XmATTACH_FORM,
                                     NULL);
        XmStringFree(s);
        s = CMPSTR((String) _DtCancelString);
        cancel = XtVaCreateManagedWidget("cancel", xmPushButtonGadgetClass,
                                     form, XmNlabelString, s,
                                     XmNtopAttachment, XmATTACH_WIDGET,
                                     XmNtopWidget, scCmdField,
                                     XmNtopOffset, 10,
                                     XmNrightAttachment, XmATTACH_FORM,
                                     XmNbottomAttachment, XmATTACH_FORM,
                                     NULL);
        XmStringFree(s);
        XtAddCallback(ok, XmNactivateCallback, ScDialogCB, (XtPointer) 1);
        XtAddCallback(cancel, XmNactivateCallback, ScDialogCB, (XtPointer) 0);
        XtAddCallback(scCmdField, XmNactivateCallback, ScDialogCB,
                      (XtPointer) 1);
    }
    scNewLabel[0] = scNewSpec[0] = '\0';
    XmTextFieldSetString(scKeyField, "");
    XmTextFieldSetString(scCmdField, "");
    XtManageChild(scDialog);
    XmProcessTraversal(scKeyField, XmTRAVERSE_CURRENT);
}

static void
ScRemoveCB(Widget w, XtPointer client_data, XtPointer call_data)
{
    Panel *p = (Panel *) client_data;
    int    row = PanelSelected(p);

    if (row < 0 || row >= scN)
        return;
    memmove(&scList[row], &scList[row + 1],
            (scN - row - 1) * sizeof(Shortcut));
    scN--;
    if (!ScWrite())
        PanelSetStatus(p, MSG(121, "The shortcuts could not be saved."));
    ScRefresh(p);
}

void
popup_shortcutsBB(Widget shell)
{
    if (!scPanel)
    {
        scPanel = PanelCreate(shell, "shortcutsDialog",
                              MSG(113, "Settings - Shortcuts"), NULL);
        scPanel->refresh = ScRefresh;
        PanelButton(scPanel, MSG(115, "Add..."), ScAddCB);
        PanelButton(scPanel, MSG(59, "Remove"), ScRemoveCB);
    }
    if (XtIsManaged(scPanel->dialog))
        ScRefresh(scPanel);
    else
        XtManageChild(scPanel->dialog);
    XMapRaised(style.display, XtWindow(XtParent(scPanel->dialog)));
}

/* Search, Displays, Sound, Controllers, Users, Region, Input, Removable
 * Media and Window Borders: they use the generic Panel above. */
#include "SysPanelsMore.c"
#include "PanelApps.c"
