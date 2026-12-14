/*
 * CDE - Common Desktop Environment
 *
 * Copyright (c) 1993-2012, The Open Group. All rights reserved.
 *
 * These libraries and programs are free software; you can
 * redistribute them and/or modify them under the terms of the GNU
 * Lesser General Public License as published by the Free Software
 * Foundation; either version 2 of the License, or (at your option)
 * any later version.
 *
 * These libraries and programs are distributed in the hope that
 * they will be useful, but WITHOUT ANY WARRANTY; without even the
 * implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
 * PURPOSE. See the GNU Lesser General Public License for more
 * details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with these libraries and programs; if not, write
 * to the Free Software Foundation, Inc., 51 Franklin Street, Fifth
 * Floor, Boston, MA 02110-1301 USA
 */
/*                                                                      *
 * (c) Copyright 1993, 1994 Hewlett-Packard Company                     *
 * (c) Copyright 1993, 1994 International Business Machines Corp.       *
 * (c) Copyright 1993, 1994 Sun Microsystems, Inc.                      *
 * (c) Copyright 1993, 1994 Novell, Inc.                                *
 */

#include <limits.h>
#include <stdlib.h>
#include <wchar.h>
#include "TermHeader.h"
#include "TermPrimP.h"
#include "TermPrimDebug.h"
#include "TermPrimRenderP.h"
#include "TermPrimRenderFont.h"

/* The font's code for each wide character: its Unicode value when
 * wchar_t holds Unicode and the font covers it (an iso10646-1 font, or
 * an 8-bit one for U+0000..U+00FF); otherwise the locale's single-byte
 * code, or '?'.
 */
static void
WcToChar2b(XFontStruct *fs, const wchar_t *wcs, int len, XChar2b *out)
{
    int i;
    unsigned long top = fs->max_byte1 ? 0xffffUL : 0xffUL;

    for (i = 0; i < len; i++) {
	unsigned long code = (unsigned long) wcs[i];
#ifndef __STDC_ISO_10646__
	char mb[MB_LEN_MAX];

	code = (wctomb(mb, wcs[i]) == 1) ? (unsigned char) mb[0] : '?';
#endif
	if (code > top)
	    code = '?';
	out[i].byte1 = (unsigned char) (code >> 8);
	out[i].byte2 = (unsigned char) (code & 0xff);
    }
}

static void
FontRenderFunction(
    Widget		  w,
    TermFont		  font,
    Pixel		  fg,
    Pixel		  bg,
    unsigned long	  flags,
    int			  x,
    int			  y,
    unsigned char	 *string,
    int			  len
)
{
    DtTermPrimitiveWidget tw = (DtTermPrimitiveWidget) w;
    struct termData *tpd = tw->term.tpd;
    XGCValues values;
    unsigned long valueMask;
    XFontStruct *fontStruct = (XFontStruct *) font->fontInfo;

    /* set the renderGC... */
    valueMask = (unsigned long) 0;

    /* set the foreground... */
    if (TermIS_SECURE(flags)) {
	if (tpd->renderGC.foreground != bg) {
	    tpd->renderGC.foreground = bg;
	    values.foreground = bg;
	    valueMask |= GCForeground;
	}
    } else {
	if (tpd->renderGC.foreground != fg) {
	    tpd->renderGC.foreground = fg;
	    values.foreground = fg;
	    valueMask |= GCForeground;
	}
    }

    /* set background... */
    if (tpd->renderGC.background != bg) {
	tpd->renderGC.background = bg;
	values.background = bg;
	valueMask |= GCBackground;
    }

    /* set the font for renderGC if necessary */
    if (tpd->renderGC.fid != fontStruct->fid) {
	tpd->renderGC.fid = fontStruct->fid;
	values.font = fontStruct->fid;
	valueMask |= GCFont;
    }

    if (valueMask) {
	(void) XChangeGC(XtDisplay(w), tpd->renderGC.gc, valueMask,
		&values);
    }

    /* draw image string a line of text... */
    if (isDebugFSet('t', 1)) {
#ifdef	BBA
#pragma BBA_IGNORE
#endif	/*BBA*/
	/* Fill in the text area so we can see what is going to
	 * be displayed...
	 */
	(void) XFillRectangle(XtDisplay(w),
		XtWindow(w),
		tpd->renderGC.gc,
		x,
		y,
		tpd->cellWidth * len,
		tpd->cellHeight);
	(void) XSync(XtDisplay(w), False);
	(void) shortSleep(100000);
    }
			
    if (tpd->mbCurMax > 1) {
	/* In a multibyte locale the buffer holds wchar_t, not bytes
	 * (see _DtTermPrimInsertText): draw it with the 16-bit calls,
	 * which take 8-bit fonts (byte1 0) and ISO 10646 fonts alike.
	 * Drawn as bytes, each character came out followed by three
	 * empty cells.
	 */
	XChar2b local[128];
	XChar2b *c2b = len <= 128 ? local :
		(XChar2b *) XtMalloc(len * sizeof(XChar2b));

	WcToChar2b(fontStruct, (wchar_t *) string, len, c2b);
	(void) XDrawImageString16(XtDisplay(w), XtWindow(w),
		tpd->renderGC.gc, x, y + fontStruct->ascent, c2b, len);
	if (TermIS_OVERSTRIKE(flags))
	    (void) XDrawString16(XtDisplay(w), XtWindow(w),
		    tpd->renderGC.gc, x + 1, y + fontStruct->ascent, c2b, len);
	if (c2b != local)
	    XtFree((char *) c2b);
    } else {
    (void) XDrawImageString(XtDisplay(w),	/* Display		*/
	    XtWindow(w),			/* Drawable		*/
	    tpd->renderGC.gc,			/* GC			*/
	    x,					/* x			*/
	    y + fontStruct->ascent,		/* y			*/
	    (char *) string,			/* string		*/
	    len);				/* length		*/

    /* handle overstrike... */
    if (TermIS_OVERSTRIKE(flags)) {
	(void) XDrawString(XtDisplay(w),	/* Display		*/
		XtWindow(w),			/* Drawable		*/
		tpd->renderGC.gc,		/* GC			*/
		x + 1,				/* x			*/
		y + fontStruct->ascent,		/* y			*/
		(char *) string,		/* string		*/
		len);				/* length		*/
    }

    }

    /* handle the underline enhancement... */
    /* draw the underline... */
    if (TermIS_UNDERLINE(flags)) {
	XDrawLine(XtDisplay(w),			/* Display		*/
		XtWindow(w),			/* Window		*/
		tpd->renderGC.gc,		/* GC			*/
		x,				/* X1			*/
		y + tpd->cellHeight - 1,		/* Y1			*/
		x + len * tpd->cellWidth,	/* X2			*/
		y + tpd->cellHeight - 1);	/* Y2			*/
    }
}

static void
FontDestroyFunction(
    Widget		  w,
    TermFont		  font
)
{
    (void) XtFree((char *) font);
}

static void
FontExtentsFunction(
    Widget		  w,
    TermFont		  font,
    unsigned char	 *string,
    int			  len,
    int			 *widthReturn,
    int			 *heightReturn,
    int			 *ascentReturn
)
{
    XFontStruct *fontStruct = (XFontStruct *) font->fontInfo;

    if (widthReturn) {
	*widthReturn = len * fontStruct->max_bounds.width;
    }
    if (heightReturn) {
	*heightReturn = fontStruct->ascent + fontStruct->descent;
    }
    if (ascentReturn) {
	*ascentReturn = fontStruct->ascent;
    }
    return;
}

TermFont
_DtTermPrimRenderFontCreate(
    Widget		  w,
    XFontStruct		 *fontStruct
)
{
    TermFont termFont;

    termFont = (TermFont) XtMalloc(sizeof(TermFontRec));
    termFont->renderFunction = FontRenderFunction;
    termFont->destroyFunction = FontDestroyFunction;
    termFont->extentsFunction = FontExtentsFunction;
    termFont->fontInfo = (XtPointer) fontStruct;

    return(termFont);
}
