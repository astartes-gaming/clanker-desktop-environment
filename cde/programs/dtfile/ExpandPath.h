/*
 * ExpandPath.h - expanding a typed path's variables safely, for dtfile
 * and its copy dialog (dtfile_copy).  Include once, after <cde_config.h>,
 * <string.h>, <stdlib.h>, <pwd.h> and Xt.
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 */
#ifndef DTFILE_EXPANDPATH_H
#define DTFILE_EXPANDPATH_H

#ifdef HAVE_WORDEXP_H
#include <wordexp.h>
#endif

/*
 * Expand environment variables (and ~, globs) in a typed path the way
 * "echo path" did, but with wordexp() and command substitution refused,
 * so a path holding $(...) or `...` can't run commands.  Returns the
 * words joined by spaces (or only the first word), or NULL.
 */
#ifndef HAVE_WORDEXP_H
/* Without wordexp() (OpenBSD): a leading ~ or ~user, and $VAR and
 * ${VAR}, expanded by hand; nothing is ever run. */
static char *
ExpandPathVars(const char *path, int first_only)
{
    size_t cap = strlen(path) + 1, n = 0;
    char *out = XtMalloc(cap);
    const char *p = path;

#define PUT(str, l) do { size_t l_ = (l); \
        if (n + l_ + 1 > cap) { cap = (n + l_ + 1) * 2; \
            out = XtRealloc(out, cap); } \
        memcpy(out + n, (str), l_); n += l_; } while (0)

    while (*p == ' ' || *p == '\t')
        p++;
    if (*p == '~') {
        const char *e = p + 1, *home = NULL;
        while (*e && *e != '/' && *e != ' ')
            e++;
        if (e == p + 1)
            home = getenv("HOME");
        else {
            char user[256];
            struct passwd *pw;
            size_t ul = e - p - 1;
            if (ul < sizeof(user)) {
                memcpy(user, p + 1, ul);
                user[ul] = '\0';
                if ((pw = getpwnam(user)) != NULL)
                    home = pw->pw_dir;
            }
        }
        if (home) {
            PUT(home, strlen(home));
            p = e;
        }
    }
    while (*p) {
        if (first_only && (*p == ' ' || *p == '\t'))
            break;
        if (*p == '$' && (p[1] == '{' || p[1] == '_' ||
                          (p[1] >= 'A' && p[1] <= 'Z') ||
                          (p[1] >= 'a' && p[1] <= 'z'))) {
            char name[256];
            const char *v, *q = p + 1;
            size_t nl = 0;
            int brace = (*q == '{');
            if (brace)
                q++;
            while ((*q == '_' || (*q >= 'A' && *q <= 'Z') ||
                    (*q >= 'a' && *q <= 'z') || (*q >= '0' && *q <= '9')) &&
                   nl < sizeof(name) - 1)
                name[nl++] = *q++;
            name[nl] = '\0';
            if (brace && *q != '}') {
                PUT(p, 1);
                p++;
                continue;
            }
            if (brace)
                q++;
            if ((v = getenv(name)) != NULL)
                PUT(v, strlen(v));
            p = q;
            continue;
        }
        PUT(p, 1);
        p++;
    }
#undef PUT
    while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '\t'))
        n--;
    out[n] = '\0';
    if (n == 0) {
        XtFree(out);
        return NULL;
    }
    return out;
}
#else
static char *
ExpandPathVars(const char *path, int first_only)
{
    wordexp_t we;
    char *out;
    size_t i, len = 0;

    if (wordexp(path, &we, WRDE_NOCMD) != 0)
        return NULL;
    if (we.we_wordc == 0) {
        wordfree(&we);
        return NULL;
    }
    if (first_only)
        len = strlen(we.we_wordv[0]) + 1;
    else
        for (i = 0; i < we.we_wordc; i++)
            len += strlen(we.we_wordv[i]) + 1;
    out = XtMalloc(len);
    out[0] = '\0';
    for (i = 0; i < (first_only ? 1 : we.we_wordc); i++) {
        if (i) strcat(out, " ");
        strcat(out, we.we_wordv[i]);
    }
    wordfree(&we);
    return out;
}
#endif /* HAVE_WORDEXP_H */

#endif /* DTFILE_EXPANDPATH_H */
