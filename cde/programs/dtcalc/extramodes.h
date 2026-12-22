/*
 * Clanker: extra calculator modes.  Each one is a window of its own,
 * opened from the Mode list or the keypad's right-click menu, and lives
 * in its own source file:
 *
 *   units.c     Units     (message set 6)
 *   everyday.c  Everyday  (message set 7)
 *
 * parent is the calculator's main window (X->kframe).
 */
#ifndef _dtcalc_extramodes_h
#define _dtcalc_extramodes_h

#include <X11/Intrinsic.h>

void units_show(Widget parent);
void everyday_show(Widget parent);

#endif
