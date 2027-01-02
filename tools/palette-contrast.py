#!/usr/bin/python3
"""Check CDE palettes (*.dp) for readable text: palette-contrast.py [-v] FILE.dp...

For every color set of a palette, derive the foreground, select, top and
bottom shadow colors the way Settings > Color (dtstyle) and the color
server (dtsession) do on a high-color display -- Motif's default color
calculation, XmGetColorCalculation(), with the default thresholds
(foregroundThreshold 70, lightThreshold 93, darkThreshold 20) -- and
measure the WCAG 2 contrast ratio of the text color on:

  bg  the set's background (windows, menus, title bars, Front Panel)
  sc  its select color (armed buttons, and the text field and list
      color of the GTK/Qt theme made from the palette)

Exit status 1 if any ratio is below 4.5 (WCAG AA, normal text).

The color derivation is a port of lib/Xm/Color.c (CalculateColorsRGB and
friends) from Motif 2.3.8, (c) The Open Group, LGPL 2.1 or later.
"""
import sys

MAX = 65535
PCT = MAX // 100                        # XmCOLOR_PERCENTILE
FG_T, LITE_T, DARK_T = 70 * PCT, 93 * PCT, 20 * PCT
AA = 4.5

# Which parts of the desktop use each set (Motif ColorObj and dtwm
# defaults for a high-color display).
ROLES = ["active window", "inactive window", "workspace 1",
         "text fields/lists/terminal", "windows (primary)",
         "dialogs (secondary), workspace 3", "workspace 4", "Front Panel"]


def cdiv(a, b):
    """C integer division (truncates toward zero)."""
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b >= 0) else -q


def brightness(c):
    r, g, b = c
    intensity = (r + g + b) // 3
    lum = int(0.30 * r + 0.59 * g + 0.11 * b)
    light = (min(c) + max(c)) // 2
    return (intensity * 75 + light * 0 + lum * 25) // 100


def derive(bg):
    """fg, sc, ts, bs for background bg (16-bit components)."""
    br = brightness(bg)
    fg = (0, 0, 0) if br > FG_T else (MAX, MAX, MAX)
    if br < DARK_T:
        up = lambda v, f: v + cdiv(f * (MAX - v), 100)
        sc = tuple(up(v, 15) for v in bg)
        bs = tuple(up(v, 30) for v in bg)
        ts = tuple(up(v, 50) for v in bg)
    elif br > LITE_T:
        dn = lambda v, f: v - cdiv(v * f, 100)
        sc = tuple(dn(v, 15) for v in bg)
        bs = tuple(dn(v, 40) for v in bg)
        ts = tuple(dn(v, 20) for v in bg)
    else:
        f_sc = 15 + cdiv(br * (15 - 15), MAX)
        f_bs = 60 + cdiv(br * (40 - 60), MAX)
        f_ts = 50 + cdiv(br * (60 - 50), MAX)
        sc = tuple(v - cdiv(v * f_sc, 100) for v in bg)
        bs = tuple(v - cdiv(v * f_bs, 100) for v in bg)
        ts = tuple(v + cdiv(f_ts * (MAX - v), 100) for v in bg)
    return fg, sc, ts, bs


def luminance(c):
    def lin(v):
        s = (v >> 8) / 255.0
        return s / 12.92 if s <= 0.03928 else ((s + 0.055) / 1.055) ** 2.4
    r, g, b = (lin(v) for v in c)
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def ratio(a, b):
    la, lb = luminance(a), luminance(b)
    if la < lb:
        la, lb = lb, la
    return (la + 0.05) / (lb + 0.05)


NAMES = {"black": (0, 0, 0), "white": (MAX, MAX, MAX)}


def parse(spec):
    """#rgb, #rrggbb, #rrrgggbbb, #rrrrggggbbbb (X color syntax)."""
    h = spec.strip().split(":")[0]
    if h.lower() in NAMES:
        return NAMES[h.lower()]
    if not h.startswith("#") or len(h) - 1 not in (3, 6, 9, 12):
        raise ValueError("bad color %r" % spec)
    n = (len(h) - 1) // 3
    out = []
    for i in range(3):
        v = int(h[1 + i * n:1 + (i + 1) * n], 16)
        # X scales short specs by shifting left (XParseColor)
        out.append(v << (16 - 4 * n))
    return tuple(out)


def hexrgb(c):
    return "#%02x%02x%02x" % tuple(v >> 8 for v in c)


def check(path, verbose):
    with open(path) as f:
        lines = [l for l in f.read().split("\n") if l.strip()][:8]
    bad = 0
    for i, line in enumerate(lines):
        try:
            bg = parse(line)
        except ValueError as e:
            print("%s set %d: %s" % (path, i + 1, e))
            bad += 1
            continue
        fg, sc, _, _ = derive(bg)
        r_bg, r_sc = ratio(fg, bg), ratio(fg, sc)
        ok = r_bg >= AA and r_sc >= AA
        if not ok:
            bad += 1
        if verbose or not ok:
            print("%s set %d %-34s bg %s sc %s fg %s  %5.2f %5.2f %s"
                  % (path, i + 1, "(" + ROLES[i] + ")", hexrgb(bg),
                     hexrgb(sc), hexrgb(fg), r_bg, r_sc,
                     "ok" if ok else "LOW"))
    if len(lines) != 8:
        print("%s: %d colors, want 8" % (path, len(lines)))
        bad += 1
    return bad


def main(argv):
    verbose = "-v" in argv
    files = [a for a in argv if a != "-v"]
    if not files:
        sys.stderr.write(__doc__)
        return 2
    bad = 0
    for p in files:
        bad += check(p, verbose)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
