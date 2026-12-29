/*
 * recent.c - the File menu's "Open Recent" list.
 *
 * The files opened most recently (newest first, at most RECENT_MAX) are
 * kept one per line in ~/.dt/dtpad-recent, shared by every dtpad of the
 * user.  The file is replaced atomically (written to a temporary file in
 * the same folder, then renamed) and is readable only by its owner.
 * Each name appears once: reading skips repeats and adding moves the name
 * to the top, so the file is rewritten without them on the next open.
 * Names with a newline and files in temporary folders are not recorded.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>

#include "dtpad.h"

#define RECENT_MAX	10
#define RECENT_LINE	4096

static char *
RecentPath(void)
{
    static char path[1024];
    const char *home = getenv("HOME");

    if (!home || !*home ||
        snprintf(path, sizeof(path), "%s/.dt/dtpad-recent", home) >=
        (int) sizeof(path))
        return NULL;
    return path;
}

/*
 * Read the list into names[] (each XtMalloc'd); returns the count.
 * A name already read is skipped, so a file with repeated lines (written
 * by an older dtpad, or by hand) still gives max different names, newest
 * first.
 */
int
RecentRead(char **names, int max)
{
    char *path = RecentPath();
    char line[RECENT_LINE];
    FILE *fp;
    int n = 0, i;

    if (!path || (fp = fopen(path, "r")) == NULL)
        return 0;
    while (n < max && fgets(line, sizeof(line), fp)) {
        size_t len = strlen(line);

        if (len > 0 && line[len - 1] == '\n')
            line[--len] = '\0';
        else if (!feof(fp)) {		/* longer than a line: skip it */
            int c;

            while ((c = getc(fp)) != EOF && c != '\n')
                ;
            continue;
        }
        if (line[0] != '/')
            continue;
        for (i = 0; i < n; i++)
            if (strcmp(names[i], line) == 0)
                break;
        if (i < n)			/* already listed: keep the newer */
            continue;
        names[n++] = XtNewString(line);
    }
    fclose(fp);
    return n;
}

void
RecentFree(char **names, int n)
{
    while (n-- > 0)
        XtFree(names[n]);
}

static Boolean
IsTempPath(const char *p)
{
    const char *t = getenv("TMPDIR");
    size_t len;

    if (strncmp(p, "/tmp/", 5) == 0 || strncmp(p, "/var/tmp/", 9) == 0)
        return True;
    if (t && (len = strlen(t)) > 1 && strncmp(p, t, len) == 0 &&
        (p[len] == '/' || t[len - 1] == '/'))
        return True;
    return False;
}

/* Put name (made absolute) at the top of the list. */
void
RecentAdd(const char *name)
{
    char abs[RECENT_LINE], tmp[1100];
    char *old[RECENT_MAX];
    char *path = RecentPath();
    int n, i, fd, kept;
    FILE *fp;

    if (!path || !name || !*name || strchr(name, '\n'))
        return;
    if (name[0] == '/') {
        if (strlen(name) >= sizeof(abs))
            return;
        strcpy(abs, name);
    } else {
        char cwd[RECENT_LINE];

        if (!getcwd(cwd, sizeof(cwd)) ||
            snprintf(abs, sizeof(abs), "%s/%s", cwd, name) >=
            (int) sizeof(abs))
            return;
    }
    if (IsTempPath(abs))
        return;

    n = RecentRead(old, RECENT_MAX);

    if (snprintf(tmp, sizeof(tmp), "%s.XXXXXX", path) >= (int) sizeof(tmp))
        goto done;
    if ((fd = mkstemp(tmp)) < 0)
        goto done;
    (void) fchmod(fd, S_IRUSR | S_IWUSR);
    if ((fp = fdopen(fd, "w")) == NULL) {
        close(fd);
        unlink(tmp);
        goto done;
    }
    fprintf(fp, "%s\n", abs);
    for (i = 0, kept = 1; i < n && kept < RECENT_MAX; i++)
        if (strcmp(old[i], abs) != 0) {
            fprintf(fp, "%s\n", old[i]);
            kept++;
        }
    if (fclose(fp) != 0 || rename(tmp, path) != 0)
        unlink(tmp);
done:
    RecentFree(old, n);
}
