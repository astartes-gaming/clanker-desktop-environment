/*
 * Laptop.c - Style Manager's laptop settings switch; see Laptop.h.
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>

#include "Laptop.h"

#ifndef CDE_INSTALLATION_TOP
#define CDE_INSTALLATION_TOP "/usr/dt"
#endif

/* What the Front Panel shows when laptop settings are on. */
static const char laptopFp[] =
"# Laptop settings: written by the Style Manager (Settings > Session >\n"
"# Laptop settings).  Remove this file, or turn the setting off there,\n"
"# to hide the laptop controls again.\n"
"\n"
"CONTROL BrightnessUp\n"
"{\n"
"  TYPE\t\t\ticon\n"
"  CONTAINER_NAME\tQuickSettingsSubpanel\n"
"  CONTAINER_TYPE\tSUBPANEL\n"
"  POSITION_HINTS\t4\n"
"  ICON\t\t\tDtScrn\n"
"  LABEL\t\t\tBrightness Up\n"
"  PUSH_ACTION\t\tDtBrightnessUp\n"
"}\n"
"\n"
"CONTROL BrightnessDown\n"
"{\n"
"  TYPE\t\t\ticon\n"
"  CONTAINER_NAME\tQuickSettingsSubpanel\n"
"  CONTAINER_TYPE\tSUBPANEL\n"
"  POSITION_HINTS\t5\n"
"  ICON\t\t\tDtScrn\n"
"  LABEL\t\t\tBrightness Down\n"
"  PUSH_ACTION\t\tDtBrightnessDown\n"
"}\n";

static void
FpPath(char *buf, size_t len)
{
    const char *home = getenv("HOME");
    snprintf(buf, len, "%s/.dt/types/laptop.fp", home ? home : "");
}

Boolean
LaptopSettingsShown(void)
{
    char path[1100];

    FpPath(path, sizeof(path));
    return access(path, F_OK) == 0;
}

Boolean
LaptopSettingsShow(Boolean on)
{
    char path[1100];
    FILE *fp;
    Boolean ok;

    FpPath(path, sizeof(path));
    if (on)
    {
        char dir[1100], *slash;

        snprintf(dir, sizeof(dir), "%s", path);
        if ((slash = strrchr(dir, '/')) != NULL)
        {
            *slash = '\0';
            mkdir(dir, 0755);
        }
        ok = (fp = fopen(path, "w")) != NULL &&
             fputs(laptopFp, fp) >= 0;
        if (fp && fclose(fp) != 0)
            ok = False;
    }
    else
        ok = unlink(path) == 0 || errno == ENOENT;

    /* The Front Panel is built when dtwm starts: have it start again
     * (its windows stay as they are). */
    if (ok)
        (void) system(CDE_INSTALLATION_TOP "/bin/dtaction ReloadPanel &");
    return ok;
}
