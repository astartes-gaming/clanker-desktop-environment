/*
 * Clanker: extra calculator modes.  Each one is a window of its own,
 * opened from the Mode list or the keypad's right-click menu, and lives
 * in its own source file:
 *
 *   units.c     Units     (message set 6)
 *   everyday.c  Everyday  (message set 7)
 *
 * history.c (message set 8) is the History window of results, opened
 * from the Options menu or the right-click menu; do_calc() calls
 * history_begin() and history_end() around each operation.
 *
 * parent is the calculator's main window (X->kframe).
 */
#ifndef _dtcalc_extramodes_h
#define _dtcalc_extramodes_h

#include <X11/Intrinsic.h>

void units_show(Widget parent);
void everyday_show(Widget parent);
void history_show(Widget parent);
void history_begin(void);
void history_end(void);

#endif
