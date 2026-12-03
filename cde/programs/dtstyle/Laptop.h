/*
 * Laptop.h - Style Manager's laptop settings switch.
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 */
#ifndef _Laptop_h
#define _Laptop_h

#include <X11/Intrinsic.h>

/* Laptop settings (the Front Panel's brightness controls, the touchpad
 * part of Mouse, the suspend options of Session) are hidden unless
 * turned on in Settings > Session.  The Front Panel file that adds the
 * brightness controls, ~/.dt/types/laptop.fp, is the setting. */
extern Boolean LaptopSettingsShown(void);

/* Turn them on or off: write or remove that file and reload the Front
 * Panel.  False if the file could not be written or removed. */
extern Boolean LaptopSettingsShow(Boolean on);

#endif /* _Laptop_h */
