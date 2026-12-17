/*
 * WmRemember.c - remember where each application's window was.
 *
 * When a top-level window closes, its position is kept under its
 * WM_CLASS (class and name).  The next window of that application that
 * does not ask for a position itself (and is not a dialog) opens there,
 * unless another window of the application is already open (it then
 * gets the usual automatic placement, so windows do not stack).  The
 * place is still kept on screen by positionOnScreen.
 *
 * The list (at most REM_MAX applications, most recent first) is kept in
 * ~/.dt/dtwm-positions as "x<TAB>y<TAB>class<TAB>name" lines, replaced
 * atomically and readable only by the user.  The rememberPositions
 * resource (default True) turns this off.
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>

#include "WmGlobal.h"
#include "WmRemember.h"

#define REM_MAX		64
#define REM_LINE	1024

typedef struct {
    char *cls;
    char *name;
    int   x, y;
} RemEntry;

static RemEntry remTab[REM_MAX];
static int	remCount;
static Boolean	remLoaded;

static char *
RemPath (void)
{
    static char path[1024];
    const char *home = getenv ("HOME");

    if (!home || !*home ||
	snprintf (path, sizeof (path), "%s/.dt/dtwm-positions", home) >=
	(int) sizeof (path))
	return NULL;
    return path;
}

/* A WM_CLASS part we can store on one line. */
static Boolean
RemUsable (const char *s)
{
    if (!s || !*s || strlen (s) > 200)
	return False;
    for (; *s; s++)
	if (*s == '\t' || *s == '\n' || *s == '\r')
	    return False;
    return True;
}

static char *
RemDup (const char *s)
{
    char *d = malloc (strlen (s) + 1);

    if (d)
	strcpy (d, s);
    return d;
}

static void
RemLoad (void)
{
    char line[REM_LINE], *p, *cls, *name, *end;
    char *path;
    FILE *fp;
    long x, y;

    remLoaded = True;
    if ((path = RemPath ()) == NULL || (fp = fopen (path, "r")) == NULL)
	return;
    while (remCount < REM_MAX && fgets (line, sizeof (line), fp))
    {
	if ((p = strchr (line, '\n')) == NULL)
	    break;			/* overlong or truncated: stop */
	*p = '\0';
	x = strtol (line, &end, 10);
	if (end == line || *end != '\t')
	    continue;
	p = end + 1;
	y = strtol (p, &end, 10);
	if (end == p || *end != '\t')
	    continue;
	cls = end + 1;
	if ((name = strchr (cls, '\t')) == NULL)
	    continue;
	*name++ = '\0';
	if (!RemUsable (cls) || !RemUsable (name) ||
	    x < -32768 || x > 32767 || y < -32768 || y > 32767)
	    continue;
	if ((remTab[remCount].cls = RemDup (cls)) == NULL)
	    break;
	if ((remTab[remCount].name = RemDup (name)) == NULL)
	{
	    free (remTab[remCount].cls);
	    break;
	}
	remTab[remCount].x = (int) x;
	remTab[remCount].y = (int) y;
	remCount++;
    }
    fclose (fp);
}

static void
RemSave (void)
{
    char *path = RemPath ();
    char tmp[1100];
    FILE *fp;
    int fd, i;

    if (!path ||
	snprintf (tmp, sizeof (tmp), "%s.XXXXXX", path) >= (int) sizeof (tmp))
	return;
    if ((fd = mkstemp (tmp)) < 0)
	return;
    (void) fchmod (fd, S_IRUSR | S_IWUSR);
    if ((fp = fdopen (fd, "w")) == NULL)
    {
	close (fd);
	unlink (tmp);
	return;
    }
    for (i = 0; i < remCount; i++)
	fprintf (fp, "%d\t%d\t%s\t%s\n", remTab[i].x, remTab[i].y,
		 remTab[i].cls, remTab[i].name);
    if (fclose (fp) != 0 || rename (tmp, path) != 0)
	unlink (tmp);
}

static int
RemFind (const char *cls, const char *name)
{
    int i;

    for (i = 0; i < remCount; i++)
	if (strcmp (remTab[i].cls, cls) == 0 &&
	    strcmp (remTab[i].name, name) == 0)
	    return i;
    return -1;
}

/* An application window we track: top level, not ours, has WM_CLASS. */
static Boolean
RemTracked (ClientData *pcd)
{
    return (pcd && pcd->pSD && pcd->pSD->rememberPositions &&
	    !(pcd->clientFlags & (CLIENT_WM_CLIENTS | CLIENT_TRANSIENT)) &&
	    !pcd->pECD && !pcd->pPRCD &&
	    !(pcd->dtwmBehaviors & DtWM_BEHAVIOR_SUBPANEL) &&
	    RemUsable (pcd->clientClass) && RemUsable (pcd->clientName));
}

Boolean
RememberLookup (ClientData *pcd, int *pX, int *pY)
{
    ClientListEntry *pCLE;
    int i;

    if (!RemTracked (pcd))
	return False;
    if (!remLoaded)
	RemLoad ();
    if ((i = RemFind (pcd->clientClass, pcd->clientName)) < 0)
	return False;

    /* Another window of the application is open: don't stack on it. */
    for (pCLE = pcd->pSD->clientList; pCLE; pCLE = pCLE->nextSibling)
    {
	ClientData *o = pCLE->pCD;

	if (!o || o == pcd || pCLE->type != NORMAL_STATE)
	    continue;
	if (o->clientClass && o->clientName &&
	    strcmp (o->clientClass, pcd->clientClass) == 0 &&
	    strcmp (o->clientName, pcd->clientName) == 0)
	    return False;
    }

    *pX = remTab[i].x;
    *pY = remTab[i].y;
    return True;
}

void
RememberRecord (ClientData *pcd)
{
    RemEntry e;
    int i;

    if (!RemTracked (pcd) || pcd->snapTiled)
	return;
    if (!remLoaded)
	RemLoad ();

    i = RemFind (pcd->clientClass, pcd->clientName);
    if (i >= 0)
    {
	if (remTab[i].x == pcd->clientX && remTab[i].y == pcd->clientY &&
	    i == 0)
	    return;			/* nothing changed */
	e = remTab[i];
    }
    else
    {
	if ((e.cls = RemDup (pcd->clientClass)) == NULL)
	    return;
	if ((e.name = RemDup (pcd->clientName)) == NULL)
	{
	    free (e.cls);
	    return;
	}
	if (remCount == REM_MAX)	/* drop the oldest */
	{
	    free (remTab[REM_MAX - 1].cls);
	    free (remTab[REM_MAX - 1].name);
	    remCount--;
	}
	i = remCount++;
    }
    e.x = pcd->clientX;
    e.y = pcd->clientY;
    memmove (&remTab[1], &remTab[0], (size_t) i * sizeof (RemEntry));
    remTab[0] = e;
    RemSave ();
}
