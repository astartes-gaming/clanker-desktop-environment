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

static char *
CacheDir(void)
{
   static char dir[1024];
   const char *xdg = getenv("XDG_CACHE_HOME");
   const char *home = getenv("HOME");

   if (dir[0])
      return dir;
   if (xdg && *xdg)
      snprintf(dir, sizeof(dir), "%s/dtfile/thumbs", xdg);
   else
      snprintf(dir, sizeof(dir), "%s/.cache/dtfile/thumbs", home ? home : "/tmp");
   return dir;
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
   use_picture = False;
   {
      FILE *f = fopen(src, "rb");
      unsigned char h[26];
      if (f)
      {
         if (fread(h, 1, sizeof(h), f) == sizeof(h) &&
             memcmp(h, "\211PNG\r\n\032\n", 8) == 0 &&
             memcmp(h + 12, "IHDR", 4) == 0)
         {
            unsigned long pw = ((unsigned long) h[16] << 24) | (h[17] << 16) |
                               (h[18] << 8) | h[19];
            unsigned long ph = ((unsigned long) h[20] << 24) | (h[21] << 16) |
                               (h[22] << 8) | h[23];
            if (pw == 0 || ph == 0 || pw * ph > MAX_PREVIEW_PIXELS)
            {
               fclose(f);
               return False;
            }
            use_picture = (h[25] != 6);     /* 6: RGBA */
         }
         fclose(f);
      }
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
   snprintf(out, sizeof(out), "%s/%016llx-%dx%d.pm", dir, h, max_w, max_h);
   if (access(out, R_OK) == 0)
      return Intern(out);

   {
      char d[1024];
      snprintf(d, sizeof(d), "%s", dir);
      MakeDirs(d);
   }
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
   FILE *f = fopen(path, "r");
   char line[1024];
   Boolean in_entry = False;
   char *icon = NULL;

   if (f == NULL)
      return NULL;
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
FindThemeIcon(const char *name, int want)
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
      char *icon = DesktopIconKey(path), *file = NULL;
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
   if (stat(path, &st) != 0 || st.st_size > 512 * 1024)
      return NULL;

   snprintf(key, sizeof(key), "%s|%ld|%ld|x%d", path, (long) st.st_size,
            (long) st.st_mtime, k);
   {
      const char *home = getenv("HOME");
      const char *xdg = getenv("XDG_CACHE_HOME");
      char dir[1024];
      if (xdg && *xdg)
         snprintf(dir, sizeof(dir), "%s/dtfile/icons", xdg);
      else
         snprintf(dir, sizeof(dir), "%s/.cache/dtfile/icons", home ? home : "/tmp");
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
          w > 0 && h > 0 && nc > 0 && cpp > 0 && n >= 1 + nc + h)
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
               if ((int) strlen(row) < w * cpp)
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
            ok = (i == h) && fclose(f) == 0;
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
