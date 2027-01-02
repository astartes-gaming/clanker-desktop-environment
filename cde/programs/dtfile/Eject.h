/*
 * Eject.h - eject removable media from the File Manager.
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 */
#ifndef _Eject_h
#define _Eject_h

#include <Xm/Xm.h>

/* True when `path` is on (exact: is the mount point of) a removable
 * medium that can be ejected here.  *mnt_out gets the mount point
 * (XtMalloc'd) when mnt_out is not NULL. */
extern Boolean EjectCanEject(const char *path, Boolean exact,
                             char **mnt_out);

/* Activate callback.  client_data is a mount point string owned by the
 * caller, or NULL to eject the medium holding the current folder of the
 * view the menu was posted from. */
extern void EjectMedia(Widget w, XtPointer client_data, XtPointer call_data);

#endif /* _Eject_h */
