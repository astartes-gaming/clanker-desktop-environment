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
/* $XConsortium: PrintSubSys.C /main/4 1996/01/17 18:02:47 lehors $ */
/*                                                                      *
 * (c) Copyright 1993, 1994 Hewlett-Packard Company                     *
 * (c) Copyright 1993, 1994 International Business Machines Corp.       *
 * (c) Copyright 1993, 1994 Sun Microsystems, Inc.                      *
 * (c) Copyright 1993, 1994 Novell, Inc.                                *
 */

#include "PrintSubSys.h"
#include "Queue.h"

#include <string.h>
#include <stdlib.h>

#ifdef aix
const char *LIST_QUEUES = "lsallq | grep -v '^bsh$' | sort";
#else
// One line per queue: name, then the fields Queue's GET_ATTRS gives
// (device, remote host, remote printer), separated by tabs, so opening
// a queue does not run lpstat again.  Network printers that CUPS 2.2+
// found on its own (IPP Everywhere, AirPrint) have no queue yet, so
// "lpstat -v" omits them; "lpstat -e" lists them too, and CUPS makes
// the queue when the first job is sent.  Older systems reject -e and
// add nothing.
const char *LIST_QUEUES = "{ LANG=C lpstat -v; "
			    "LANG=C lpstat -e 2>/dev/null | "
			    "sed 's/^/dest-e /'; } | "
			    "nawk '"
			    " $1 == \"dest-e\" "
			    "   { "
			    "      q = $2; "
			    "      if (q == \"\" || (q in seen)) next; "
			    "      seen[q] = 1; order[n++] = q; dev[q] = \"driverless\"; "
			    "      next "
			    "   } "
			    " $2 == \"for\" "
			    "   { "
			    "      x = match($3, /:/); "
			    "      q = substr($3, 1, x-1); "
			    "      if (q == \"\") next; "
			    "      if (!(q in seen)) { seen[q] = 1; order[n++] = q } "
			    "      if ($1 == \"device\") dev[q] = $4; "
			    "      else if ($1 == \"system\") { "
			    "         rh[q] = $4; y = match($7, /\\)/); "
			    "         rp[q] = (y == 0) ? q : substr($7, 1, y - 1) } "
			    "   } "
			    " END { for (i = 0; i < n; i++) { q = order[i]; "
			    "         print q, dev[q], rh[q], rp[q] } }' "
			    "OFS='\t' | sort";
#endif

// Object Class Name
const char *PRINTSUBSYSTEM = "PrintSubSystem";

PrintSubSystem::PrintSubSystem(BaseObj *parent)
	: BaseObj(parent, "PrintSubSystem")
{
   _displayName = strdup(MESSAGE(PrinterMenuL));
   _details = strdup("Status   Number   Owner      Date       Time       Size");
}

PrintSubSystem::~PrintSubSystem()
{
   // Empty
}

void PrintSubSystem::InitChildren()
{
   char *std_out;
   if (RunCommand(LIST_QUEUES, &std_out))
    {
      Error("InitChildren method could not list queues.");
    }
   else
    {
#ifdef aix
      char *queue = strtok(std_out, " \n");
      while (queue && *queue)
       {
         new Queue(this, queue);
         queue = strtok(NULL, " \n");
       }
#else
      char *line = std_out, *next, *tab;
      for (; line && *line; line = next)
       {
         if ((next = strchr(line, '\n')) != NULL)
            *next++ = '\0';
         if ((tab = strchr(line, '\t')) == NULL || tab == line)
            continue;
         *tab++ = '\0';
         new Queue(this, line, tab);
       }
#endif
    }
   free(std_out);	// malloc'd by Invoke
}
