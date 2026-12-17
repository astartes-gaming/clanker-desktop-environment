/*
 * Preview.c - picture previews for File Manager icons.
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 *
 (PNG, JPEG, XPM) show a small copy of themselves,
 *   and .desktop application entries show the application's own icon
 *   (their Icon= key, looked up like the freedesktop icon themes do).
 *   An icon data type whose ICON is a full path to such a picture is
 *   shrunk the same way, so App Manager entries made from applications
 *   look right too.
 *
 *   Motif reads the picture; the copy is shrunk here (box filter) and
 *   written as an XPM file under ~/.cache/dtfile/thumbs, named after the
 *   file's path, size and modification time.  The icon gadget then loads
 *   that small file through Motif's own pixmap cache.  Only icons that
 *   are being shown ask for a preview (the File Manager creates icons
 *   lazily, visible ones first), and each picture is only shrunk once.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <time.h>
#include <pwd.h>

#include <Xm/Xm.h>
#include <Xm/IconFileP.h>     /* XmeFlushIconFileCache */
#include <X11/xpm.h>
#include <Dt/PictureP.h>          /* PNG through libpng */

#include "Preview.h"

extern int DesktopScaleStep(void);       /* SharedProcs.c */

#define MAX_PREVIEW_FILE_SIZE   (24L * 1024 * 1024)
#define MAX_PREVIEW_PIXELS      (40UL * 1000 * 1000)
#define MAX_FAILED              256

/* Paths that could not be shown, so they are not read again and again. */
static char *failed[MAX_FAILED];
static int   n_failed;

/*
 * The icon gadget keeps the XmNimageName pointer it is given and tells a
 * new image from the old one by comparing pointers, so every preview
 * path is handed out as one permanent string per path.
 */
typedef struct _Interned { struct _Interned *next; char *s; } Interned;
static Interned *interned[512];

static char *
Intern(const char *s)
{
   unsigned h = 5381;
   const char *p;
   Interned *e;

   for (p = s; *p; p++)
      h = h * 33 + (unsigned char) *p;
   h %= XtNumber(interned);
   for (e = interned[h]; e; e = e->next)
      if (strcmp(e->s, s) == 0)
         return e->s;
   e = (Interned *) XtMalloc(sizeof(Interned));
   e->s = XtNewString(s);
   e->next = interned[h];
   interned[h] = e;
   return e->s;
}

static Boolean
HasSuffix(const char *name, const char *suffix)
{
   size_t n = strlen(name), s = strlen(suffix);
   return n >= s && strcasecmp(name + n - s, suffix) == 0;
}

static Boolean
IsPicture(const char *name)
{
   return HasSuffix(name, ".png") || HasSuffix(name, ".jpg") ||
          HasSuffix(name, ".jpeg") || HasSuffix(name, ".xpm");
}

static Boolean
Failed(const char *path)
{
   int i;
   for (i = 0; i < n_failed; i++)
      if (strcmp(failed[i], path) == 0)
         return True;
   return False;
}

static void
RememberFailure(const char *path)
{
   if (n_failed < MAX_FAILED)
      failed[n_failed++] = XtNewString(path);
}

/* Clanker: the cache lives in the user's own folders only.  Without
   HOME, the password database's home (never a shared /tmp folder,
   where another user could own the cache and plant links). */
static const char *
HomeDir(void)
{
   const char *home = getenv("HOME");
   struct passwd *pw;

   if (home && *home == '/')
      return home;
   if ((pw = getpwuid(getuid())) != NULL && pw->pw_dir &&
       *pw->pw_dir == '/')
      return pw->pw_dir;
   return NULL;
}

/* "<cache>/dtfile/<leaf>", or NULL without a home folder. */
static Boolean
CachePath(char *dir, size_t len, const char *leaf)
{
   const char *xdg = getenv("XDG_CACHE_HOME");
   const char *home;

   if (xdg && *xdg == '/')
      return snprintf(dir, len, "%s/dtfile/%s", xdg, leaf) < (int) len;
   if ((home = HomeDir()) == NULL)
      return False;
   return snprintf(dir, len, "%s/.cache/dtfile/%s", home, leaf) < (int) len;
}

static char *
CacheDir(void)
{
   static char dir[1024];
   static Boolean tried;

   if (!tried)
   {
      tried = True;
      if (!CachePath(dir, sizeof(dir), "thumbs"))
         dir[0] = '\0';
   }
   return dir[0] ? dir : NULL;
}

static void
MakeDirs(char *path)
{
   char *p;
   for (p = path + 1; *p; p++)
      if (*p == '/')
      {
         *p = '\0';
         mkdir(path, 0700);
         *p = '/';
      }
   mkdir(path, 0700);
}

/* Clanker: create dir if needed and use it only when it is a real
   folder of ours that nobody else can write to (temporary files in it
   have predictable names).  The answer is remembered per folder. */
static Boolean
PrivateDir(const char *dir)
{
   static char okDir[2][1024];
   struct stat st;
   char d[1024];
   int i;

   for (i = 0; i < 2; i++)
      if (okDir[i][0] && strcmp(okDir[i], dir) == 0)
         return True;
   if (snprintf(d, sizeof(d), "%s", dir) >= (int) sizeof(d))
      return False;
   MakeDirs(d);
   if (lstat(dir, &st) != 0 || !S_ISDIR(st.st_mode) ||
       st.st_uid != geteuid() || (st.st_mode & (S_IWGRP | S_IWOTH)))
      return False;
   for (i = 0; i < 2; i++)
      if (!okDir[i][0])
      {
         snprintf(okDir[i], sizeof(okDir[i]), "%s", dir);
         break;
      }
   return True;
}

/* 64-bit FNV-1a */
static unsigned long long
Hash(const char *s, unsigned long long h)
{
   if (h == 0)
      h = 1469598103934665603ULL;
   for (; *s; s++)
   {
      h ^= (unsigned char) *s;
      h *= 1099511628211ULL;
   }
   return h;
}

static int
MaskShift(unsigned long mask)
{
   int s = 0;
   if (mask == 0)
      return 0;
   while (!(mask & 1))
   {
      mask >>= 1;
      s++;
   }
   return s;
}

static void
FreeFull(Screen *scr, Pixmap p, Boolean picture)
{
   if (picture)
      _DtDestroyPicturePixmap(scr, p);
   else
      XmDestroyPixmap(scr, p);
}

/*
 * Read `src` with Motif, shrink it to fit max_w x max_h and write it to
 * `dst` as XPM.  Returns True when `dst` was written.
 */

/* Clanker: image size from the file header (PNG, GIF, JPEG, XPM).
   Returns False when it can't be read.  *picture is set for PNGs
   Motif can't read itself (anything but RGBA). */
static Boolean
ImageDims(const char *src, unsigned long *w, unsigned long *h,
          Boolean *picture)
{
   FILE *f = fopen(src, "rb");
   unsigned char b[32];
   Boolean ok = False;
   size_t n;

   *picture = False;
   if (f == NULL)
      return False;
   n = fread(b, 1, sizeof(b), f);
   if (n >= 26 && memcmp(b, "\211PNG\r\n\032\n", 8) == 0 &&
       memcmp(b + 12, "IHDR", 4) == 0)
   {
      *w = ((unsigned long) b[16] << 24) | ((unsigned long) b[17] << 16) |
           ((unsigned long) b[18] << 8) | b[19];
      *h = ((unsigned long) b[20] << 24) | ((unsigned long) b[21] << 16) |
           ((unsigned long) b[22] << 8) | b[23];
      *picture = (b[25] != 6);     /* 6: RGBA */
      ok = True;
   }
   else if (n >= 10 && memcmp(b, "GIF8", 4) == 0)
   {
      *w = b[6] | ((unsigned long) b[7] << 8);
      *h = b[8] | ((unsigned long) b[9] << 8);
      ok = True;
   }
   else if (n >= 4 && b[0] == 0xFF && b[1] == 0xD8)
   {
      /* walk the JPEG markers to the first SOFn */
      int c;
      long len;
      if (fseek(f, 2, SEEK_SET) == 0)
         for (;;)
         {
            while ((c = getc(f)) != EOF && c != 0xFF)
               ;
            while (c == 0xFF)
               c = getc(f);
            if (c == EOF || c == 0xD9 || c == 0xDA)
               break;
            if (c >= 0xD0 && c <= 0xD7)
               continue;            /* no length */
            len = (long) getc(f) << 8;
            len |= getc(f);
            if (len < 2)
               break;
            if (c >= 0xC0 && c <= 0xCF && c != 0xC4 && c != 0xC8 &&
                c != 0xCC)
            {
               unsigned char s[5];
               if (fread(s, 1, 5, f) == 5)
               {
                  *h = ((unsigned long) s[1] << 8) | s[2];
                  *w = ((unsigned long) s[3] << 8) | s[4];
                  ok = True;
               }
               break;
            }
            if (fseek(f, len - 2, SEEK_CUR) != 0)
               break;
         }
   }
   else
   {
      /* XPM: the first string holds "width height colours cpp" */
      char line[256];
      int lines = 0;
      rewind(f);
      while (lines++ < 64 && fgets(line, sizeof(line), f))
      {
         char *q = strchr(line, '"');
         long a, c;
         if (q && sscanf(q + 1, "%ld %ld", &a, &c) == 2)
         {
            if (a > 0 && c > 0)
            {
               *w = a;
               *h = c;
               ok = True;
            }
            break;
         }
      }
   }
   fclose(f);
   return ok;
}

static Boolean
Shrink(Widget w, const char *src, const char *dst,
       int max_w, int max_h, Pixel background)
{
   Display *dpy = XtDisplay(w);
   Screen *scr = XtScreen(w);
   int depth = DefaultDepthOfScreen(scr);
   Visual *vis = DefaultVisualOfScreen(scr);
   Pixmap full, small;
   Window root;
   int x, y;
   unsigned int fw, fh, bw, fdepth;
   int tw, th, ox, oy;
   XImage *in, *out;
   GC gc;
   Boolean ok = False;
   int rs, gs, bs;
   unsigned long rm, gm, bmask;
   Boolean use_picture;

   /* Motif reads RGBA PNGs right but not RGB, palette or grey ones;
      CDE's picture loader reads those with libpng (without alpha). */
   /* Clanker: read the size from the header before decoding, for
      every format, and give up (generic icon) when it can't be read
      or is too big; the check can't overflow. */
   {
      unsigned long pw, ph;
      if (!ImageDims(src, &pw, &ph, &use_picture) ||
          pw == 0 || ph == 0 || pw > 32767 || ph > 32767 ||
          pw > MAX_PREVIEW_PIXELS / ph)
         return False;
   }

   if (use_picture)
      full = _DtGetPicturePixmap(scr, (char *) src,
                                 BlackPixelOfScreen(scr), background);
   else
      full = XmGetPixmapByDepth(scr, (char *) src,
                                BlackPixelOfScreen(scr), background, depth);
   if (full == XmUNSPECIFIED_PIXMAP || full == None)
      return False;

   if (!XGetGeometry(dpy, full, &root, &x, &y, &fw, &fh, &bw, &fdepth) ||
       fw == 0 || fh == 0)
   {
      FreeFull(scr, full, use_picture);
      return False;
   }

   /* fit, keeping the proportions; never enlarge */
   if ((int) fw <= max_w && (int) fh <= max_h)
   {
      tw = fw;
      th = fh;
   }
   else if ((double) fw / max_w > (double) fh / max_h)
   {
      tw = max_w;
      th = (int) ((double) fh * max_w / fw + 0.5);
   }
   else
   {
      th = max_h;
      tw = (int) ((double) fw * max_h / fh + 0.5);
   }
   if (tw < 1) tw = 1;
   if (th < 1) th = 1;

   in = XGetImage(dpy, full, 0, 0, fw, fh, AllPlanes, ZPixmap);
   FreeFull(scr, full, use_picture);
   if (in == NULL)
      return False;

   /* The copy is always max_w x max_h, the picture centred on the
      background: every icon then takes the same room and the labels of
      a list line up. */
   out = XCreateImage(dpy, vis, depth, ZPixmap, 0, NULL, max_w, max_h,
                      BitmapPad(dpy), 0);
   if (out == NULL)
   {
      XDestroyImage(in);
      return False;
   }
   out->data = malloc((size_t) out->bytes_per_line * max_h);
   if (out->data == NULL)
   {
      XDestroyImage(in);
      XDestroyImage(out);
      return False;
   }

   for (y = 0; y < max_h; y++)
      for (x = 0; x < max_w; x++)
         XPutPixel(out, x, y, background);
   ox = (max_w - tw) / 2;
   oy = (max_h - th) / 2;

   rm = vis->red_mask; gm = vis->green_mask; bmask = vis->blue_mask;
   rs = MaskShift(rm); gs = MaskShift(gm); bs = MaskShift(bmask);

   for (y = 0; y < th; y++)
   {
      int y0 = (int) ((long) y * fh / th), y1 = (int) ((long) (y + 1) * fh / th);
      if (y1 <= y0) y1 = y0 + 1;
      for (x = 0; x < tw; x++)
      {
         int x0 = (int) ((long) x * fw / tw), x1 = (int) ((long) (x + 1) * fw / tw);
         unsigned long pixel;
         if (x1 <= x0) x1 = x0 + 1;

         if (vis->class == TrueColor || vis->class == DirectColor)
         {
            /* average the box */
            unsigned long r = 0, g = 0, b = 0, n = 0;
            int sx, sy;
            for (sy = y0; sy < y1; sy++)
               for (sx = x0; sx < x1; sx++)
               {
                  unsigned long p = XGetPixel(in, sx, sy);
                  r += (p & rm) >> rs;
                  g += (p & gm) >> gs;
                  b += (p & bmask) >> bs;
                  n++;
               }
            pixel = (((r / n) << rs) & rm) | (((g / n) << gs) & gm) |
                    (((b / n) << bs) & bmask);
         }
         else
            pixel = XGetPixel(in, (x0 + x1) / 2, (y0 + y1) / 2);
         XPutPixel(out, ox + x, oy + y, pixel);
      }
   }
   XDestroyImage(in);

   small = XCreatePixmap(dpy, RootWindowOfScreen(scr), max_w, max_h, depth);
   gc = XCreateGC(dpy, small, 0, NULL);
   XPutImage(dpy, small, gc, out, 0, 0, 0, 0, max_w, max_h);
   XFreeGC(dpy, gc);
   XDestroyImage(out);

   {
      /* write to a temporary name, then rename: a half-written file must
         never be picked up by another File Manager window */
      char tmp[1100];
      snprintf(tmp, sizeof(tmp), "%s.%ld.tmp", dst, (long) getpid());
      if (XpmWriteFileFromPixmap(dpy, tmp, small, None, NULL) == XpmSuccess &&
          rename(tmp, dst) == 0)
         ok = True;
      else
         unlink(tmp);
   }
   XFreePixmap(dpy, small);
   return ok;
}

/*
 * The cached small copy of `path` (a picture), made if needed.
 * Returns a permanent string (see Intern), or NULL.
 */
static char *
PreviewOf(Widget w, const char *path, int max_w, int max_h, Pixel background)
{
   static char out[1100];
   struct stat st;
   char key[1200];
   unsigned long long h;
   char *dir;

   if (Failed(path))
      return NULL;
   if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) ||
       st.st_size == 0 || st.st_size > MAX_PREVIEW_FILE_SIZE)
      return NULL;

   snprintf(key, sizeof(key), "%s|%ld|%ld|%lx", path, (long) st.st_size,
            (long) st.st_mtime, (unsigned long) background);
   h = Hash(key, 0);

   dir = CacheDir();
   if (dir == NULL || !PrivateDir(dir))
      return NULL;
   snprintf(out, sizeof(out), "%s/%016llx-%dx%d.pm", dir, h, max_w, max_h);
   if (access(out, R_OK) == 0)
      return Intern(out);
   if (!Shrink(w, path, out, max_w, max_h, background))
   {
      RememberFailure(path);
      return NULL;
   }
   /* Motif remembers which files a folder held; make it look again. */
   XmeFlushIconFileCache(dir);
   return Intern(out);
}

/* ---------------------------------------------------------------------
 * .desktop files: find the application's icon
 * ------------------------------------------------------------------- */

static char *
DesktopIconKey(const char *path)
{
   FILE *f;
   char line[1024];
   Boolean in_entry = False;
   char *icon = NULL;
   struct stat st;
   int fd;

   /* Clanker: a FIFO or device named *.desktop hung dtfile.  Open
      without blocking, then check the open file itself. */
#ifndef O_NOCTTY
#define O_NOCTTY 0
#endif
   fd = open(path, O_RDONLY | O_NONBLOCK | O_NOCTTY);
   if (fd < 0)
      return NULL;
   if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) ||
       st.st_size > 64 * 1024 || (f = fdopen(fd, "r")) == NULL)
   {
      close(fd);
      return NULL;
   }
   while (fgets(line, sizeof(line), f))
   {
      char *p = line, *e;
      if (*p == '[')
      {
         in_entry = strncmp(p, "[Desktop Entry]", 15) == 0;
         continue;
      }
      if (!in_entry || strncmp(p, "Icon", 4) != 0)
         continue;
      p += 4;
      while (*p == ' ' || *p == '\t') p++;
      if (*p != '=')
         continue;              /* Icon[xx]= and the like */
      p++;
      while (*p == ' ' || *p == '\t') p++;
      e = p + strlen(p);
      while (e > p && isspace((unsigned char) e[-1])) *--e = '\0';
      if (*p)
         icon = XtNewString(p);
      break;
   }
   fclose(f);
   return icon;
}

static Boolean
Exists(char *buf, size_t len, const char *fmt, const char *a,
       const char *b, const char *c)
{
   snprintf(buf, len, fmt, a, b, c);
   return access(buf, R_OK) == 0;
}

/* Look an icon name up in the hicolor theme and /usr/share/pixmaps. */
static char *
FindThemeIconUncached(const char *name, int want)
{
   static char found[1100];
   static const char *sizes_big[] = { "48x48", "64x64", "32x32", "96x96",
      "128x128", "256x256", "512x512", "24x24", "22x22", "16x16", NULL };
   static const char *sizes_small[] = { "16x16", "22x22", "24x24", "32x32",
      "48x48", "64x64", "128x128", "256x256", NULL };
   static const char *exts[] = { "png", "xpm", NULL };
   const char *home = getenv("HOME");
   const char *data_dirs = getenv("XDG_DATA_DIRS");
   char bases[8][600];
   int nb = 0, b, s, e;
   const char **sizes = want <= 24 ? sizes_small : sizes_big;

   if (home)
   {
      snprintf(bases[nb++], 600, "%s/.local/share/icons", home);
      snprintf(bases[nb++], 600, "%s/.local/share/flatpak/exports/share/icons", home);
   }
   if (data_dirs && *data_dirs)
   {
      char *copy = XtNewString(data_dirs), *tok, *save = NULL;
      for (tok = strtok_r(copy, ":", &save); tok && nb < 7;
           tok = strtok_r(NULL, ":", &save))
         snprintf(bases[nb++], 600, "%s/icons", tok);
      XtFree(copy);
   }
   else
   {
      snprintf(bases[nb++], 600, "/usr/local/share/icons");
      snprintf(bases[nb++], 600, "/usr/share/icons");
      snprintf(bases[nb++], 600, "/var/lib/flatpak/exports/share/icons");
   }

   for (s = 0; sizes[s]; s++)
      for (b = 0; b < nb; b++)
         for (e = 0; exts[e]; e++)
         {
            char fmt[64];
            snprintf(fmt, sizeof(fmt), "%%s/hicolor/%%s/apps/%%s.%s", exts[e]);
            if (Exists(found, sizeof(found), fmt, bases[b], sizes[s], name))
               return found;
         }

   for (e = 0; exts[e]; e++)
   {
      char fmt[64];
      snprintf(fmt, sizeof(fmt), "/usr/share/pixmaps/%%s%%s%%s.%s", exts[e]);
      if (Exists(found, sizeof(found), fmt, name, "", ""))
         return found;
   }
   return NULL;
}

/* Clanker: the lookup above can cost ~140 access() calls; remember
   answers (misses too) for a minute.  Small fixed table, C89. */
#define ICON_MEMO 128
static struct
{
   char *name;                  /* XtMalloc'd; NULL: empty slot */
   int small;
   char *file;                  /* NULL: not found */
   time_t when;
} icon_memo[ICON_MEMO];

static char *
FindThemeIcon(const char *name, int want)
{
   int small = want <= 24;
   unsigned i = (unsigned) (Hash(name, 0) % ICON_MEMO);
   time_t now = time(NULL);
   char *found;

   if (icon_memo[i].name && icon_memo[i].small == small &&
       strcmp(icon_memo[i].name, name) == 0 &&
       now - icon_memo[i].when < 60)
      return icon_memo[i].file;
   found = FindThemeIconUncached(name, want);
   XtFree(icon_memo[i].name);
   XtFree(icon_memo[i].file);
   icon_memo[i].name = XtNewString(name);
   icon_memo[i].small = small;
   icon_memo[i].file = found ? XtNewString(found) : NULL;
   icon_memo[i].when = now;
   return icon_memo[i].file;
}

/* Clanker: the Icon= key of each .desktop file, by path, size and
   mtime, so redraws don't reopen and reparse every file. */
#define KEY_MEMO 256
static struct
{
   char *path;
   off_t size;
   time_t mtime;
   char *icon;                  /* NULL: none */
} key_memo[KEY_MEMO];

static char *
CachedDesktopIconKey(const char *path)
{
   struct stat st;
   unsigned i;
   char *icon;

   if (stat(path, &st) != 0)
      return NULL;
   i = (unsigned) (Hash(path, 0) % KEY_MEMO);
   if (key_memo[i].path && strcmp(key_memo[i].path, path) == 0 &&
       key_memo[i].size == st.st_size && key_memo[i].mtime == st.st_mtime)
      return key_memo[i].icon ? XtNewString(key_memo[i].icon) : NULL;
   icon = DesktopIconKey(path);
   XtFree(key_memo[i].path);
   XtFree(key_memo[i].icon);
   key_memo[i].path = XtNewString(path);
   key_memo[i].size = st.st_size;
   key_memo[i].mtime = st.st_mtime;
   key_memo[i].icon = icon ? XtNewString(icon) : NULL;
   return icon;
}

/* ---------------------------------------------------------------------
 * Entry point
 * ------------------------------------------------------------------- */

char *
GetPreviewImage(Widget w, const char *dir, const char *name,
                const char *icon_file, int max_w, int max_h,
                Pixel background)
{
   char path[1100];

   if (max_w <= 0 || max_h <= 0 || name == NULL)
      return NULL;
   /* Same size as CDE's own icons (16 tiny, 32 medium, 48 large; 64 on
      a scaled desktop), whatever room the view leaves around them, so
      previews sit in line. */
   {
      /* the icon cells grow with the desktop scale; the icons in them
         are the next larger set (step 1) or doubled (step 2, 3) */
      int step = DesktopScaleStep();
      int cell = step >= 2 ? max_w / step : max_w;
      int side = cell <= 24 * (step == 1 ? 2 : 1) ? 16 : 32;

      if (step == 1)
         side = side == 16 ? 32 : 48;
      else if (step >= 2)
         side *= step;
      if (side < max_w) max_w = side;
      if (side < max_h) max_h = side;
   }
   snprintf(path, sizeof(path), "%s/%s", strcmp(dir, "/") ? dir : "", name);

   if (IsPicture(name))
      return PreviewOf(w, path, max_w, max_h, background);

   if (HasSuffix(name, ".desktop"))
   {
      char *icon = CachedDesktopIconKey(path), *file = NULL;
      char *result = NULL;

      if (icon == NULL)
         return NULL;
      if (icon[0] == '/')
         file = IsPicture(icon) ? icon : NULL;
      else
      {
         /* an Icon= value may carry an extension it should not */
         char *dot = strrchr(icon, '.');
         if (dot && IsPicture(icon))
            *dot = '\0';
         file = FindThemeIcon(icon, max_w);
      }
      if (file)
         result = PreviewOf(w, file, max_w, max_h, background);
      XtFree(icon);
      return result;
   }

   /* a data type or action whose ICON is a full path to a picture */
   if (icon_file && icon_file[0] == '/' &&
       (HasSuffix(icon_file, ".png") || HasSuffix(icon_file, ".jpg") ||
        HasSuffix(icon_file, ".jpeg")))
      return PreviewOf(w, icon_file, max_w, max_h, background);

   return NULL;
}

/* ---------------------------------------------------------------------
 * Icons for a scaled (HiDPI) desktop: the XPM file with every pixel
 * repeated `k` times across and down.  The colour table is kept as it
 * is, so symbolic colours (the palette) still apply.
 * ------------------------------------------------------------------- */

/* The C strings of an XPM file, in order. */
static char **
XpmStrings(const char *text, int *count)
{
   char **v = NULL;
   int n = 0;
   const char *p = text;

   while (*p)
   {
      if (p[0] == '/' && p[1] == '*')
      {
         const char *e = strstr(p + 2, "*/");
         if (!e) break;
         p = e + 2;
      }
      else if (*p == '"')
      {
         const char *e = strchr(p + 1, '"');
         if (!e) break;
         v = (char **) XtRealloc((char *) v, (n + 1) * sizeof(char *));
         v[n] = XtMalloc(e - p);
         memcpy(v[n], p + 1, e - p - 1);
         v[n][e - p - 1] = '\0';
         n++;
         p = e + 1;
      }
      else
         p++;
   }
   *count = n;
   return v;
}

char *
ScaledIconFile(const char *path, int k)
{
   char out[1100], key[1200];
   struct stat st;
   FILE *f;
   char *text = NULL, **v = NULL;
   int n = 0, w, h, nc, cpp, i, x, r;
   long len;
   Boolean ok = False;

   if (k < 2 || path == NULL || !HasSuffix(path, ".pm"))
      return NULL;
   if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) ||
       st.st_size > 512 * 1024)       /* Clanker: no FIFOs/devices */
      return NULL;

   snprintf(key, sizeof(key), "%s|%ld|%ld|x%d", path, (long) st.st_size,
            (long) st.st_mtime, k);
   {
      char dir[1024];
      if (!CachePath(dir, sizeof(dir), "icons") || !PrivateDir(dir))
         return NULL;
      snprintf(out, sizeof(out), "%s/%016llx.pm", dir, Hash(key, 0));
      if (access(out, R_OK) == 0)
         return XtNewString(out);
      MakeDirs(dir);

      if ((f = fopen(path, "r")) == NULL)
         return NULL;
      len = st.st_size;
      text = XtMalloc(len + 1);
      len = fread(text, 1, len, f);
      text[len] = '\0';
      fclose(f);

      v = XpmStrings(text, &n);
      if (n >= 1 && sscanf(v[0], "%d %d %d %d", &w, &h, &nc, &cpp) == 4 &&
          w > 0 && h > 0 && nc > 0 && cpp > 0 &&
          /* Clanker: bound before any arithmetic */
          w <= 1024 && h <= 1024 && cpp <= 8 && nc < n && h <= n - 1 - nc)
      {
         char tmp[1200];
         snprintf(tmp, sizeof(tmp), "%s.%ld.tmp", out, (long) getpid());
         if ((f = fopen(tmp, "w")) != NULL)
         {
            fprintf(f, "/* XPM */\nstatic char * scaled[] = {\n");
            fprintf(f, "\"%d %d %d %d\",\n", w * k, h * k, nc, cpp);
            for (i = 1; i <= nc; i++)
               fprintf(f, "\"%s\",\n", v[i]);
            for (i = 0; i < h; i++)
            {
               const char *row = v[1 + nc + i];
               if (strlen(row) < (size_t) w * cpp)
                  break;
               for (r = 0; r < k; r++)
               {
                  fputc('"', f);
                  for (x = 0; x < w; x++)
                  {
                     int j;
                     for (j = 0; j < k; j++)
                        fwrite(row + x * cpp, 1, cpp, f);
                  }
                  fputs(i == h - 1 && r == k - 1 ? "\"};\n" : "\",\n", f);
               }
            }
            {
               int cerr = fclose(f);      /* Clanker: always close */
               ok = (i == h) && cerr == 0;
            }
            if (ok)
               ok = rename(tmp, out) == 0;
            else
               unlink(tmp);
            if (ok)
               XmeFlushIconFileCache(dir);
         }
      }
   }
   for (i = 0; i < n; i++)
      XtFree(v[i]);
   XtFree((char *) v);
   XtFree(text);
   return ok ? XtNewString(out) : NULL;
}
