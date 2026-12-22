/*
 * Clanker: the calculator's Everyday mode (percent of, percent change, discount, tip and tax).
 * Opened from the Mode list or the keypad's right-click menu (motif.c).
 * Messages: set 7 of dtcalc.msg.
 *
 * This is the starting point: one window, built on first use and
 * reused after.  Its contents are still to be written.
 */
#include <stdio.h>
#include <Xm/Xm.h>
#include <Xm/MessageB.h>
#include "calctool.h"
#include "extramodes.h"

static Widget everyday_dialog = NULL;

void
everyday_show(Widget parent)
{
  if (everyday_dialog == NULL)
    {
      Arg args[2];
      XmString title, text;

      title = XmStringCreateLocalized(GETMESSAGE(7, 1, "Everyday"));
      text = XmStringCreateLocalized(GETMESSAGE(7, 2,
                         "This calculator mode is not ready yet."));
      XtSetArg(args[0], XmNdialogTitle, title);
      XtSetArg(args[1], XmNmessageString, text);
      everyday_dialog = XmCreateInformationDialog(parent, "everydayMode", args, 2);
      XmStringFree(title);
      XmStringFree(text);
      XtUnmanageChild(XmMessageBoxGetChild(everyday_dialog,
                                           XmDIALOG_CANCEL_BUTTON));
      XtUnmanageChild(XmMessageBoxGetChild(everyday_dialog,
                                           XmDIALOG_HELP_BUTTON));
    }
  XtManageChild(everyday_dialog);
}
