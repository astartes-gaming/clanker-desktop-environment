/*
 * Preview.h - picture previews for File Manager icons.
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 */
#ifndef _Preview_h
#define _Preview_h

#include <X11/Intrinsic.h>

/* The image to show as the icon of file `name` in folder `dir`, at most
 * max_w x max_h pixels: a cached small copy of the picture itself (PNG,
 * JPEG, XPM), the application's icon for a .desktop file, or a small
 * copy of `icon_file` (the type's own icon) when that is a full path to
 * a PNG or JPEG.  NULL means "use the type's icon as usual".  The result
 * is a permanent string, the same pointer for the same preview: the icon
 * gadget keeps the pointer and compares pointers to see a change. */
extern char *GetPreviewImage(Widget w, const char *dir, const char *name,
                             const char *icon_file, int max_w, int max_h,
                             Pixel background);

/* `path` (a CDE .pm icon) with every pixel repeated k times across and
 * down, as a cached file; XtFree the result.  NULL when it cannot. */
extern char *ScaledIconFile(const char *path, int k);

#endif /* _Preview_h */
