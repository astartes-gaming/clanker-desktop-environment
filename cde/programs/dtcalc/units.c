/*
 * Clanker: the calculator's Units mode (length, mass, volume, area, speed, temperature, data).
 * Opened from the Mode list or the keypad's right-click menu (motif.c).
 * Messages: set 6 of dtcalc.msg.
 *
 * This is the starting point: one window, built on first use and
 * reused after.  Its contents are still to be written.
 */
#include <stdio.h>
#include <Xm/Xm.h>
#include <Xm/MessageB.h>
#include "calctool.h"
#include "extramodes.h"

static Widget units_dialog = NULL;

void
units_show(Widget parent)
{
  if (units_dialog == NULL)
    {
      Arg args[2];
      XmString title, text;

      title = XmStringCreateLocalized(GETMESSAGE(6, 1, "Units"));
      text = XmStringCreateLocalized(GETMESSAGE(6, 2,
                         "This calculator mode is not ready yet."));
      XtSetArg(args[0], XmNdialogTitle, title);
      XtSetArg(args[1], XmNmessageString, text);
      units_dialog = XmCreateInformationDialog(parent, "unitsMode", args, 2);
      XmStringFree(title);
      XmStringFree(text);
      XtUnmanageChild(XmMessageBoxGetChild(units_dialog,
                                           XmDIALOG_CANCEL_BUTTON));
      XtUnmanageChild(XmMessageBoxGetChild(units_dialog,
                                           XmDIALOG_HELP_BUTTON));
    }
  XtManageChild(units_dialog);
}
