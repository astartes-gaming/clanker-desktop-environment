/*
 * Eject.c - eject removable media from the File Manager.
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 *
 * A medium is "removable" here when it is a /dev block device mounted
 * under /media or /run/media (where udisks and the usual automounters
 * put USB sticks, SD cards and discs) and udisksctl is on the PATH.
 *
 * Eject moves every File Manager window out of the medium, then runs
 * a small shell script in the background: sync, udisksctl unmount,
 * then eject(1) for an optical disc or udisksctl power-off for
 * anything else.  If the unmount fails because the medium is busy,
 * the script lists the programs using it (fuser or lsof, when present)
 * so the dialog can name them.  Nothing here blocks the File Manager.
 *
 * Only Linux has udisksctl; elsewhere the Eject items stay hidden.
 */
#include <cde_config.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>

#if defined(__linux__)
#include <mntent.h>
#endif

#include <Xm/Xm.h>
#include <Xm/MessageB.h>
#include <Xm/RowColumn.h>

#include <Dt/Connect.h>
#include <Dt/SharedProcs.h>

#include "Encaps.h"
#include "SharedProcs.h"
#include "FileMgr.h"
#include "Desktop.h"
#include "Main.h"
#include "Help.h"
#include "Eject.h"

/* Most of the script's output that is kept for the dialog. */
#define EJECT_OUT_MAX 4096

/*
 * $1 mount point, $2 device, $3 1 for an optical drive.  The last line
 * is always "@@<status>":
 *   0 done, 1 unmount failed, 2 busy, 3 eject/power-off failed,
 *   4 unmounted (optical drive, no eject command).
 */
static const char ejectScript[] =
    "exec </dev/null 2>&1\n"
    /* udisks errors start with a D-Bus error name: drop it */
    "msg() { printf '%s\\n' \"$1\" | sed 's/GDBus\\.Error:[^ ]* //' | head -n 8; }\n"
    "sync\n"
    "out=$(udisksctl unmount -b \"$2\" 2>&1)\n"
    "if [ $? -ne 0 ]; then\n"
    "  case $out in\n"
    "  *[Bb]usy*)\n"
    "    if command -v fuser >/dev/null 2>&1; then\n"
    "      fuser -vm \"$1\" 2>&1 | head -n 16\n"
    "    elif command -v lsof >/dev/null 2>&1; then\n"
    "      lsof -w \"$1\" 2>/dev/null | head -n 16\n"
    "    fi\n"
    "    echo @@2; exit 0 ;;\n"
    "  esac\n"
    "  msg \"$out\"; echo @@1; exit 0\n"
    "fi\n"
    "if [ \"$3\" = 1 ]; then\n"
    "  command -v eject >/dev/null 2>&1 || { echo @@4; exit 0; }\n"
    "  out=$(eject \"$2\" 2>&1)\n"
    "  if [ $? -ne 0 ]; then\n"
    "    msg \"$out\"\n"
    "    echo @@3; exit 0\n"
    "  fi\n"
    "  echo @@0; exit 0\n"
    "fi\n"
    "out=$(udisksctl power-off -b \"$2\" 2>&1)\n"
    "if [ $? -ne 0 ]; then\n"
    "  msg \"$out\"\n"
    "  echo @@3; exit 0\n"
    "fi\n"
    "echo @@0\n";

typedef struct
{
   char *mnt;
   char *label;
   Widget parent;
   Widget working;
   XtInputId id;
   int fd;
   char out[EJECT_OUT_MAX + 1];
   int len;
} EjectJob;

static EjectJob *currentJob = NULL;


#if defined(__linux__)
/* True when an executable `name` is on the PATH. */
static Boolean
OnPath(const char *name)
{
   const char *path = getenv("PATH");
   const char *p, *end;
   char buf[MAX_PATH];
   size_t n;

   if (path == NULL || *path == '\0')
      path = "/usr/bin:/bin";
   for (p = path; ; p = end + 1)
   {
      end = strchr(p, ':');
      n = end ? (size_t)(end - p) : strlen(p);
      if (n > 0 && n + strlen(name) + 2 < sizeof(buf))
      {
         memcpy(buf, p, n);
         buf[n] = '/';
         strcpy(buf + n + 1, name);
         if (access(buf, X_OK) == 0)
            return True;
      }
      if (end == NULL)
         break;
   }
   return False;
}
#endif


/* True when `path` is `dir` or inside it. */
static Boolean
PathUnder(const char *path, const char *dir)
{
   size_t n = strlen(dir);

   if (strncmp(path, dir, n) != 0)
      return False;
   return path[n] == '\0' || path[n] == '/' || (n > 0 && dir[n - 1] == '/');
}


/*
 * Find the removable mount holding `path` (the deepest one) and its
 * device.  Both results are XtMalloc'd.
 */
static Boolean
FindMount(const char *path, Boolean exact, char **mnt_out, char **dev_out)
{
#if defined(__linux__)
   FILE *fp;
   struct mntent *me;
   const char *table;
   char *best_mnt = NULL, *best_dev = NULL;
   size_t best_len = 0;

   if (path == NULL || path[0] != '/' || !OnPath("udisksctl"))
      return False;

   /* DTFILE_MTAB lets the test suite supply a mount table. */
   table = getenv("DTFILE_MTAB");
   if (table == NULL || *table == '\0')
      table = "/proc/self/mounts";
   if ((fp = setmntent(table, "r")) == NULL)
      return False;

   while ((me = getmntent(fp)) != NULL)
   {
      size_t len = strlen(me->mnt_dir);

      if (strncmp(me->mnt_fsname, "/dev/", 5) != 0)
         continue;
      if (strncmp(me->mnt_dir, "/media/", 7) != 0 &&
          strncmp(me->mnt_dir, "/run/media/", 11) != 0)
         continue;
      if (exact ? strcmp(path, me->mnt_dir) != 0
                : !PathUnder(path, me->mnt_dir))
         continue;
      if (len <= best_len)
         continue;
      XtFree(best_mnt);
      XtFree(best_dev);
      best_mnt = XtNewString(me->mnt_dir);
      best_dev = XtNewString(me->mnt_fsname);
      best_len = len;
   }
   endmntent(fp);

   if (best_mnt == NULL)
      return False;
   if (mnt_out)
      *mnt_out = best_mnt;
   else
      XtFree(best_mnt);
   if (dev_out)
      *dev_out = best_dev;
   else
      XtFree(best_dev);
   return True;
#else
   (void) path; (void) exact; (void) mnt_out; (void) dev_out;
   return False;
#endif
}


Boolean
EjectCanEject(const char *path, Boolean exact, char **mnt_out)
{
   return FindMount(path, exact, mnt_out, NULL);
}


static void
InfoOK(Widget w, XtPointer client_data, XtPointer call_data)
{
   XtDestroyWidget(XtParent(w));
}


static void
ShowInfo(Widget parent, char *text)
{
   Widget dlg;
   XmString title, msg;
   Arg args[3];

   title = XmStringCreateLocalized(GETMESSAGE(20, 192, "File Manager - Eject"));
   msg = XmStringCreateLocalized(text);
   XtSetArg(args[0], XmNdialogTitle, title);
   XtSetArg(args[1], XmNmessageString, msg);
   dlg = XmCreateInformationDialog(parent, "ejectInfo", args, 2);
   XmStringFree(title);
   XmStringFree(msg);
   XtUnmanageChild(XmMessageBoxGetChild(dlg, XmDIALOG_CANCEL_BUTTON));
   XtUnmanageChild(XmMessageBoxGetChild(dlg, XmDIALOG_HELP_BUTTON));
   XtAddCallback(dlg, XmNokCallback, InfoOK, NULL);
   XtManageChild(dlg);
}


static void
ShowError(Widget parent, char *text)
{
   char *title = XtNewString(GETMESSAGE(20, 192, "File Manager - Eject"));

   _DtMessage(parent, title, text, NULL, HelpRequestCB);
   XtFree(title);
}


/* Build one of the result messages: fmt has a %s for the medium name
 * and, when `detail` is not NULL, a second %s for the details. */
static char *
Format(const char *fmt, const char *label, const char *detail)
{
   size_t n = strlen(fmt) + strlen(label) + (detail ? strlen(detail) : 0) + 1;
   char *s = XtMalloc(n);

   if (detail)
      (void) snprintf(s, n, fmt, label, detail);
   else
      (void) snprintf(s, n, fmt, label);
   return s;
}


/* The view closed while its medium was being ejected: report to the
 * File Manager's main shell instead. */
static void
ParentGone(Widget w, XtPointer client_data, XtPointer call_data)
{
   EjectJob *job = (EjectJob *) client_data;

   job->parent = NULL;
   job->working = NULL;   /* destroyed along with its parent */
}


static void
FinishJob(EjectJob *job)
{
   char *status, *end, *msg;
   int code = -1;

   job->out[job->len] = '\0';

   /* the status is the last "@@" line; the details come before it */
   status = NULL;
   {
      char *p = job->out;
      while ((p = strstr(p, "@@")) != NULL)
      {
         if (p == job->out || p[-1] == '\n')
            status = p;
         p += 2;
      }
   }
   if (status)
   {
      code = atoi(status + 2);
      end = status;
   }
   else
      end = job->out + job->len;
   while (end > job->out && end[-1] == '\n')
      end--;
   *end = '\0';

   if (job->parent)
      XtRemoveCallback(job->parent, XmNdestroyCallback, ParentGone,
                       (XtPointer) job);
   else
      job->parent = toplevel;
   if (job->working)
      XtDestroyWidget(job->working);

   switch (code)
   {
   case 0:
      msg = Format(GETMESSAGE(20, 194, "%s can now be removed safely."),
                   job->label, NULL);
      ShowInfo(job->parent, msg);
      break;
   case 2:
      msg = Format(GETMESSAGE(20, 196, "%s is in use and cannot be ejected.\nClose the programs and windows that use it first.\n\n%s"),
                   job->label, job->out);
      ShowError(job->parent, msg);
      break;
   case 3:
      msg = Format(GETMESSAGE(20, 197, "%s was unmounted, but it could not be ejected or powered off:\n\n%s"),
                   job->label, job->out);
      ShowError(job->parent, msg);
      break;
   case 4:
      msg = Format(GETMESSAGE(20, 200, "%s was unmounted.  Use the drive's eject button to take the disc out."),
                   job->label, NULL);
      ShowInfo(job->parent, msg);
      break;
   default:
      msg = Format(GETMESSAGE(20, 195, "%s could not be unmounted:\n\n%s"),
                   job->label, job->out);
      ShowError(job->parent, msg);
      break;
   }
   XtFree(msg);
}


static void
ReadOutput(XtPointer client_data, int *fd, XtInputId *id)
{
   EjectJob *job = (EjectJob *) client_data;
   char buf[512];
   ssize_t n;

   n = read(*fd, buf, sizeof(buf));
   if (n < 0 && (errno == EINTR || errno == EAGAIN))
      return;
   if (n > 0)
   {
      /* keep the newest output: the status line comes last */
      if (job->len + n > EJECT_OUT_MAX)
      {
         int drop = job->len + (int) n - EJECT_OUT_MAX;
         if (drop > job->len)
            drop = job->len;
         memmove(job->out, job->out + drop, job->len - drop);
         job->len -= drop;
      }
      if (n > EJECT_OUT_MAX)
         n = EJECT_OUT_MAX;
      memcpy(job->out + job->len, buf, n);
      job->len += (int) n;
      return;
   }

   /* EOF (the script is done) or a read error.  *fd and *id live in
      Xt's input record, which XtRemoveInput frees: use the job's copy. */
   XtRemoveInput(job->id);
   close(job->fd);
   FinishJob(job);
   XtFree(job->mnt);
   XtFree(job->label);
   XtFree((char *) job);
   currentJob = NULL;
}


/* Move every view that shows the medium to the folder holding it. */
static void
LeaveMount(const char *mnt)
{
   char parent[MAX_PATH];
   char *slash;
   int i;

   (void) snprintf(parent, sizeof(parent), "%s", mnt);
   slash = strrchr(parent, '/');
   if (slash && slash != parent)
      *slash = '\0';
   if (access(parent, R_OK | X_OK) != 0)
      (void) snprintf(parent, sizeof(parent), "%s", users_home_dir);

   for (i = 0; i < view_count; i++)
   {
      DialogData *dd = (DialogData *) view_set[i]->dialog_data;
      FileMgrData *fmd;

      if (dd == NULL)
         continue;
      fmd = (FileMgrData *) dd->data;
      if (fmd == NULL || fmd == trashFileMgrData || fmd->current_directory == NULL)
         continue;
      if (!PathUnder(fmd->current_directory, mnt))
         continue;
      /* a toolbox or other restricted view cannot leave its tree */
      if (fmd->restricted_directory != NULL &&
          !PathUnder(parent, fmd->restricted_directory))
         continue;
      ShowNewDirectory(fmd, home_host_name, parent);
   }
}


void
EjectMedia(Widget w, XtPointer client_data, XtPointer call_data)
{
   FileMgrRec *file_mgr_rec = NULL;
   DialogData *dialog_data;
   FileMgrData *file_mgr_data;
   Widget menu, parent;
   Arg args[1];
   char *mnt = NULL, *dev = NULL, *base, *msg;
   int pfd[2];
   pid_t pid;
   EjectJob *job;
   XmString title, text;

   if (client_data != NULL)
      menu = XtParent(w);                           /* popup menu */
   else
      menu = XmGetPostedFromWidget(XtParent(w));    /* menu bar */
   XtSetArg(args[0], XmNuserData, &file_mgr_rec);
   XtGetValues(menu, args, 1);
   if (file_mgr_rec == NULL)
      return;
   if ((dialog_data = _DtGetInstanceData((XtPointer) file_mgr_rec)) == NULL)
      return;
   file_mgr_data = (FileMgrData *) dialog_data->data;
   parent = file_mgr_rec->shell;

   if (client_data != NULL)
   {
      if (!FindMount((char *) client_data, True, &mnt, &dev))
         return;
   }
   else
   {
      /* Ignore accelerators when insensitive */
      if ((file_mgr_rec->menuStates & EJECT) == 0)
         return;
      if (!FindMount(file_mgr_data->current_directory, False, &mnt, &dev))
         return;
   }

   base = strrchr(mnt, '/');
   base = (base && base[1]) ? base + 1 : mnt;

   if (currentJob != NULL)
   {
      ShowError(parent, GETMESSAGE(20, 198, "Another medium is being ejected.  Try again when it is done."));
      XtFree(mnt);
      XtFree(dev);
      return;
   }

   LeaveMount(mnt);

   if (pipe(pfd) < 0)
   {
      msg = Format(GETMESSAGE(20, 199, "%s could not be ejected: %s"),
                   base, strerror(errno));
      ShowError(parent, msg);
      XtFree(msg);
      XtFree(mnt);
      XtFree(dev);
      return;
   }

   {
      const char *d = strrchr(dev, '/');
      const char *optical;

      d = d ? d + 1 : dev;
      optical = (strncmp(d, "sr", 2) == 0 || strncmp(d, "scd", 3) == 0)
                ? "1" : "0";

      pid = fork();
      if (pid == 0)
      {
         int fd;

         close(pfd[0]);
         if (pfd[1] != 1)
            dup2(pfd[1], 1);
         if (pfd[1] != 2)
            dup2(pfd[1], 2);
         if (pfd[1] > 2)
            close(pfd[1]);
         if ((fd = open("/dev/null", O_RDONLY)) >= 0 && fd != 0)
         {
            dup2(fd, 0);
            close(fd);
         }
         execl("/bin/sh", "sh", "-c", ejectScript, "sh", mnt, dev, optical,
               (char *) NULL);
         _exit(127);
      }
   }

   close(pfd[1]);
   if (pid < 0)
   {
      close(pfd[0]);
      msg = Format(GETMESSAGE(20, 199, "%s could not be ejected: %s"),
                   base, strerror(errno));
      ShowError(parent, msg);
      XtFree(msg);
      XtFree(mnt);
      XtFree(dev);
      return;
   }
   (void) fcntl(pfd[0], F_SETFD, FD_CLOEXEC);

   job = (EjectJob *) XtCalloc(1, sizeof(EjectJob));
   job->mnt = mnt;
   job->label = XtNewString(base);
   job->parent = parent;
   job->fd = pfd[0];
   XtFree(dev);

   /* say what is happening: sync can take a while on a slow stick */
   msg = Format(GETMESSAGE(20, 193, "Ejecting %s...\nPlease wait while its data is written."),
                job->label, NULL);
   title = XmStringCreateLocalized(GETMESSAGE(20, 192, "File Manager - Eject"));
   text = XmStringCreateLocalized(msg);
   {
      Arg wargs[2];
      XtSetArg(wargs[0], XmNdialogTitle, title);
      XtSetArg(wargs[1], XmNmessageString, text);
      job->working = XmCreateWorkingDialog(parent, "ejectWorking", wargs, 2);
   }
   XmStringFree(title);
   XmStringFree(text);
   XtFree(msg);
   XtUnmanageChild(XmMessageBoxGetChild(job->working, XmDIALOG_OK_BUTTON));
   XtUnmanageChild(XmMessageBoxGetChild(job->working, XmDIALOG_CANCEL_BUTTON));
   XtUnmanageChild(XmMessageBoxGetChild(job->working, XmDIALOG_HELP_BUTTON));
   XtManageChild(job->working);

   XtAddCallback(parent, XmNdestroyCallback, ParentGone, (XtPointer) job);
   currentJob = job;
   job->id = XtAppAddInput(XtWidgetToApplicationContext(parent), job->fd,
                           (XtPointer) XtInputReadMask, ReadOutput,
                           (XtPointer) job);
}
