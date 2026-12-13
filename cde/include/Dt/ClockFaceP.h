/*
 * ClockFaceP.h - a square analog clock, drawn like the Front Panel's,
 * for the login and lock screens in place of the logo.
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 */
#ifndef _Dt_ClockFaceP_h
#define _Dt_ClockFaceP_h

#include <X11/Intrinsic.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * An XmDrawingArea showing the time on a bevelled square face, with
 * hour marks and hour and minute hands, in the widget's own colors.  It
 * redraws once a minute (no second hand: nothing to wake an idle
 * machine for), and only while it is on screen.  Give it XmNwidth and
 * XmNheight; it draws in the largest square that fits.
 */
extern Widget _DtCreateClockFace(Widget parent, String name,
                                 ArgList args, Cardinal nargs);

/*
 * The login and lock screen picture chosen in Settings > Session
 * ("dtbranding --picture"): True for the clock.  file is the user's
 * (~/.dt/login-picture) or the system's
 * (CDE_CONFIGURATION_TOP/config/login-picture); it holds "clock" or
 * "logo".  A missing or unreadable file means the logo.
 */
extern Boolean _DtClockFaceChosen(const char *file);

#ifdef __cplusplus
}
#endif

#endif /* _Dt_ClockFaceP_h */
