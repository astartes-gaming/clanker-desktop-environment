/*
 * WmSysTray.h - the system tray: in the Front Panel, or as free-standing
 * tiles on the desktop (see WmSysTray.c).
 */
#ifndef _WmSysTray_h
#define _WmSysTray_h

#include <X11/Intrinsic.h>

struct _WmScreenData;

/* A Front Panel control of TYPE systray was created. */
void SysTrayCreate (Widget control);
/* dtwm is up on this screen: starts the tray once when
 * Dtwm*systemTrayMode is "tiles". */
void SysTrayStartTiles (struct _WmScreenData *pSD);
/* The rectangle around the tray tiles on screen (False if none). */
Boolean SysTrayTilesRect (int *x, int *y, int *w, int *h);
void SysTrayShutdown (void);

#endif
