/*
 * WmRemember.h - remember where each application's window was.
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 */
#ifndef _WmRemember_h
#define _WmRemember_h

#include "WmGlobal.h"

/* True and *pX, *pY set when pcd's application has a remembered place
 * and no other window of it is open. */
extern Boolean RememberLookup (ClientData *pcd, int *pX, int *pY);

/* Remember pcd's place (called when it is unmanaged). */
extern void RememberRecord (ClientData *pcd);

#endif /* _WmRemember_h */
