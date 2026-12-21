/*
 * WmTabs.h - tabbed window groups for dtwm.
 *
 * Part of the Clanker Desktop Environment, a fork of the Common Desktop
 * Environment; distributed under the same terms (LGPL-2.0-or-later).
 */
#ifndef _WmTabs_h
#define _WmTabs_h

#include "WmGlobal.h"

/* Window manager functions (f.tab_group, f.tab_ungroup, f.tab_next,
 * f.tab_prev). */
extern Boolean F_Tab_Group (String args, ClientData *pCD, XEvent *event);
extern Boolean F_Tab_Ungroup (String args, ClientData *pCD, XEvent *event);
extern Boolean F_Tab_Next (String args, ClientData *pCD, XEvent *event);
extern Boolean F_Tab_Prev (String args, ClientData *pCD, XEvent *event);

/* Hooks called from the rest of dtwm. */
extern void TabInitClient (ClientData *pcd);
extern void TabForget (ClientData *pcd);	/* window unmanaged */
extern void TabSyncFrom (ClientData *pcd);	/* pcd's size/place changed */
extern void TabRedrawGroup (ClientData *pcd);	/* a member's title changed */
extern Boolean TabDrawTitle (ClientData *pcd, Window win,
			     XmFontList fontList, GC gc, XRectangle *pBox);
extern Boolean TabTitleClick (ClientData *pcd, int frameX);
extern Boolean TabDropOn (ClientData *pcd, int rootX, int rootY);

#endif /* _WmTabs_h */
