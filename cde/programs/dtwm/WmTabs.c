/*
 * WmTabs.c - tabbed window groups for dtwm.
 *
 * Part of the Clanker Desktop Environment, a fork of the Common Desktop
 * Environment; distributed under the same terms (LGPL-2.0-or-later).
 *
 * Any windows can share one frame as tabs:
 *
 *  - f.tab_group ("Group Into Tabs" in the window menu) gathers the
 *    windows of the same application (WM_CLASS) on this workspace into
 *    the window's group; dropping a window's title bar on another
 *    window's title bar adds it to that window's group.
 *  - The members share one size and place and are stacked exactly on
 *    top of each other, so the one on top is the visible tab.  Nothing
 *    is unmapped: workspaces, minimizing, Alt+Tab and session saving
 *    see ordinary windows.
 *  - Each member's title bar is split into one labelled tab per member;
 *    clicking a tab raises that window.  f.tab_next and f.tab_prev
 *    (Super+PageDown/PageUp) switch from the keyboard.
 *  - f.tab_ungroup ("Ungroup Tabs") splits the group and cascades the
 *    windows so all of them can be seen.
 *
 * Plain C89 and Xlib only, so it builds wherever dtwm does.
 */

#include <string.h>

#include "WmGlobal.h"
#include "WmTabs.h"
#include "WmCDecor.h"
#include "WmEvent.h"
#include "WmFunction.h"
#include "WmGraphics.h"
#include "WmWinConf.h"
#include "WmWinState.h"
#include "WmWrkspace.h"

#define TAB_MAX		64	/* members shown/handled per group */
#define TAB_CASCADE	24	/* pixels between windows after ungrouping */

static unsigned long tabSeq = 0;	/* join order, for a stable tab order */
static Boolean tabSyncing = False;	/* guards TabSyncFrom recursion */

void
TabInitClient (ClientData *pcd)
{
    pcd->tabNext = NULL;
    pcd->tabPrev = NULL;
    pcd->tabSeq = 0;
}

static Boolean
Eligible (ClientData *pcd)
{
    return (pcd != NULL &&
	    (pcd->clientState == NORMAL_STATE ||
	     pcd->clientState == MAXIMIZED_STATE) &&
	    !(pcd->clientFlags & (ICON_BOX | FRONT_PANEL_BOX |
				  CLIENT_TRANSIENT)) &&
	    pcd->transientLeader == NULL &&
	    pcd->pECD == NULL &&
	    (pcd->decor & MWM_DECOR_TITLE) &&
	    (pcd->clientFunctions & MWM_FUNC_MOVE));
}

/* The members of pcd's group in join order (pcd alone if ungrouped). */
static int
Members (ClientData *pcd, ClientData **list)
{
    ClientData *p = pcd;
    int n = 0, i, j;

    if (pcd->tabNext == NULL)
    {
	list[0] = pcd;
	return 1;
    }
    do
    {
	if (n < TAB_MAX)
	    list[n++] = p;
	p = p->tabNext;
    } while (p != NULL && p != pcd);

    for (i = 1; i < n; i++)		/* insertion sort by tabSeq */
    {
	ClientData *t = list[i];
	for (j = i; j > 0 && list[j - 1]->tabSeq > t->tabSeq; j--)
	    list[j] = list[j - 1];
	list[j] = t;
    }
    return n;
}

static void
Unlink (ClientData *pcd)
{
    ClientData *next = pcd->tabNext, *prev = pcd->tabPrev;

    if (next == NULL)
	return;
    prev->tabNext = next;
    next->tabPrev = prev;
    pcd->tabNext = pcd->tabPrev = NULL;
    if (next->tabNext == next)		/* one left: no longer a group */
	next->tabNext = next->tabPrev = NULL;
    if (next != pcd)
	TabRedrawGroup (next);
}

/* Add pcd at the end of group's tabs. */
static void
Link (ClientData *pcd, ClientData *group)
{
    if (pcd == group)
	return;
    Unlink (pcd);
    if (group->tabNext == NULL)
    {
	group->tabNext = group->tabPrev = group;
	group->tabSeq = ++tabSeq;
    }
    pcd->tabPrev = group->tabPrev;
    pcd->tabNext = group;
    group->tabPrev->tabNext = pcd;
    group->tabPrev = pcd;
    pcd->tabSeq = ++tabSeq;
}

static void
CopyPlace (ClientData *from, ClientData *to)
{
    if (from->maxConfig)
    {
	if (!to->maxConfig)
	    SetClientState (to, MAXIMIZED_STATE, GetTimestamp ());
    }
    else
    {
	if (to->maxConfig)
	    SetClientState (to, NORMAL_STATE, GetTimestamp ());
	ProcessNewConfiguration (to,
				 from->clientX - from->clientOffset.x,
				 from->clientY - from->clientOffset.y,
				 (unsigned int) from->clientWidth,
				 (unsigned int) from->clientHeight, False);
    }
}

/* Give every other member pcd's size and place, keeping pcd on top. */
void
TabSyncFrom (ClientData *pcd)
{
    ClientData *list[TAB_MAX];
    int n, i;
    Boolean raised = False;

    if (tabSyncing || pcd == NULL || pcd->tabNext == NULL ||
	!Eligible (pcd))
	return;
    tabSyncing = True;
    n = Members (pcd, list);
    for (i = 0; i < n; i++)
	if (list[i] != pcd && Eligible (list[i]))
	{
	    if (list[i]->maxConfig != pcd->maxConfig)
		raised = True;		/* a state change may restack */
	    CopyPlace (pcd, list[i]);
	}
    if (raised)
	F_Raise (NULL, pcd, NULL);
    tabSyncing = False;
}

/* Show target's tab: give it from's size and place, raise and focus it. */
static void
Select (ClientData *from, ClientData *target)
{
    if (target == NULL || target == from)
	return;
    if (target->clientState == MINIMIZED_STATE)
	SetClientState (target, NORMAL_STATE, GetTimestamp ());
    if (!Eligible (target) || !ClientInWorkspace (ACTIVE_WS, target))
	return;
    tabSyncing = True;
    if (Eligible (from))
	CopyPlace (from, target);
    tabSyncing = False;
    F_Raise (NULL, target, NULL);
    Do_Focus_Key (target, GetTimestamp (), ALWAYS_SET_FOCUS);
    TabRedrawGroup (target);
}

void
TabRedrawGroup (ClientData *pcd)
{
    ClientData *list[TAB_MAX];
    int n, i;

    if (pcd == NULL)
	return;
    n = Members (pcd, list);
    for (i = 0; i < n; i++)
	DrawWindowTitle (list[i], True);
}

void
TabForget (ClientData *pcd)
{
    if (pcd != NULL)
	Unlink (pcd);
}

/*
 * Draw pcd's title bar as tabs.  pBox is the text area in win's
 * coordinates.  Returns False if pcd is not in a group (draw normally).
 */
Boolean
TabDrawTitle (ClientData *pcd, Window win, XmFontList fontList, GC gc,
	      XRectangle *pBox)
{
    ClientData *list[TAB_MAX];
    XRectangle seg, text;
    int n, i, w;

    if (pcd->tabNext == NULL || pBox->width < 8)
	return False;
    n = Members (pcd, list);
    w = pBox->width / n;
    XClearArea (DISPLAY, win, pBox->x, pBox->y,
		(unsigned int) pBox->width, (unsigned int) pBox->height, False);
    for (i = 0; i < n; i++)
    {
	seg.x = pBox->x + i * w;
	seg.y = pBox->y;
	seg.width = (i == n - 1) ? pBox->x + pBox->width - seg.x : w;
	seg.height = pBox->height;
	text = seg;
	if (text.width > 8)
	{
	    text.x += 4;
	    text.width -= 8;
	}
	WmDrawXmString (DISPLAY, win, fontList, CLIENT_DISPLAY_TITLE (list[i]),
			gc, text.x, text.y, text.width, &text, True);
	if (i > 0 && seg.height > 4)
	    XDrawLine (DISPLAY, win, gc, seg.x, seg.y + 2,
		       seg.x, seg.y + seg.height - 3);
	if (list[i] == pcd && seg.width > 4 && seg.height > 4)
	    XDrawRectangle (DISPLAY, win, gc, seg.x + 1, seg.y + 1,
			    (unsigned int) seg.width - 3,
			    (unsigned int) seg.height - 3);
    }
    return True;
}

/* A click (not a drag) at frameX on pcd's title bar. */
Boolean
TabTitleClick (ClientData *pcd, int frameX)
{
    ClientData *list[TAB_MAX];
    XRectangle box;
    int n, i;

    if (pcd == NULL || pcd->tabNext == NULL)
	return False;
    GetTextBox (pcd, &box);
    if (box.width == 0 || frameX < box.x || frameX >= box.x + box.width)
	return False;
    n = Members (pcd, list);
    i = (int) ((long) (frameX - box.x) * n / box.width);
    if (i < 0 || i >= n)
	return False;
    Select (pcd, list[i]);
    return True;
}

/* pcd was dragged and released at (rootX, rootY): if that is on another
 * window's title bar, add pcd to that window's tabs. */
Boolean
TabDropOn (ClientData *pcd, int rootX, int rootY)
{
    ClientListEntry *pEntry;
    ClientData *t;
    XRectangle box;
    int fx, fy;

    if (!Eligible (pcd))
	return False;
    for (pEntry = pcd->pSD->clientList; pEntry; pEntry = pEntry->nextSibling)
    {
	t = pEntry->pCD;
	if (pEntry->type != NORMAL_STATE || t == pcd || !Eligible (t) ||
	    !ClientInWorkspace (ACTIVE_WS, t))
	    continue;
	if (t->tabNext != NULL && t->tabNext == pcd->tabNext &&
	    t->tabPrev == pcd->tabPrev)
	    continue;
	fx = (t->maxConfig ? t->maxX : t->clientX) - t->clientOffset.x;
	fy = (t->maxConfig ? t->maxY : t->clientY) - t->clientOffset.y;
	GetTextBox (t, &box);
	if (rootX >= fx + box.x && rootX < fx + box.x + box.width &&
	    rootY >= fy + box.y && rootY < fy + box.y + box.height)
	{
	    Link (pcd, t);
	    tabSyncing = True;
	    CopyPlace (t, pcd);
	    tabSyncing = False;
	    F_Raise (NULL, pcd, NULL);
	    TabRedrawGroup (pcd);
	    return True;
	}
    }
    return False;
}

/* ------------------------------------------------------------------ */

Boolean
F_Tab_Group (String args, ClientData *pCD, XEvent *event)
{
    ClientListEntry *pEntry;
    ClientData *p;
    int added = 0;

    if (!Eligible (pCD) || pCD->clientClass == NULL)
	return True;
    for (pEntry = pCD->pSD->clientList; pEntry; pEntry = pEntry->nextSibling)
    {
	p = pEntry->pCD;
	if (pEntry->type != NORMAL_STATE || p == pCD || !Eligible (p) ||
	    !ClientInWorkspace (ACTIVE_WS, p) || p->clientClass == NULL ||
	    strcmp (p->clientClass, pCD->clientClass) != 0)
	    continue;
	if (p->tabNext != NULL)
	{
	    /* already in pCD's group? */
	    ClientData *q = pCD->tabNext;
	    Boolean same = False;
	    while (q != NULL && q != pCD)
	    {
		if (q == p)
		    same = True;
		q = q->tabNext;
	    }
	    if (same)
		continue;
	}
	Link (p, pCD);
	added++;
    }
    if (added)
    {
	TabSyncFrom (pCD);
	F_Raise (NULL, pCD, NULL);
	TabRedrawGroup (pCD);
    }
    return True;
}

Boolean
F_Tab_Ungroup (String args, ClientData *pCD, XEvent *event)
{
    ClientData *list[TAB_MAX];
    int n, i, k = 0;
    int x, y;

    if (pCD == NULL || pCD->tabNext == NULL)
	return True;
    n = Members (pCD, list);
    x = pCD->clientX - pCD->clientOffset.x;
    y = pCD->clientY - pCD->clientOffset.y;
    for (i = 0; i < n; i++)
	Unlink (list[i]);
    for (i = 0; i < n; i++)
    {
	DrawWindowTitle (list[i], True);
	if (list[i] == pCD || !Eligible (list[i]) || list[i]->maxConfig)
	    continue;
	k++;
	ProcessNewConfiguration (list[i], x + k * TAB_CASCADE,
				 y + k * TAB_CASCADE,
				 (unsigned int) list[i]->clientWidth,
				 (unsigned int) list[i]->clientHeight, False);
	F_Raise (NULL, list[i], NULL);
    }
    return True;
}

static void
Cycle (ClientData *pCD, int dir)
{
    ClientData *list[TAB_MAX];
    int n, i;

    if (pCD == NULL || pCD->tabNext == NULL)
	return;
    n = Members (pCD, list);
    for (i = 0; i < n && list[i] != pCD; i++)
	;
    if (i < n)
	Select (pCD, list[(i + dir + n) % n]);
}

Boolean
F_Tab_Next (String args, ClientData *pCD, XEvent *event)
{
    Cycle (pCD, 1);
    return True;
}

Boolean
F_Tab_Prev (String args, ClientData *pCD, XEvent *event)
{
    Cycle (pCD, -1);
    return True;
}
