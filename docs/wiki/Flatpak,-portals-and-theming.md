# Flatpak, portals and theming

## The CDE colors in other toolkits

Settings > Color > **Apply colors to GTK and Qt applications** writes a
GTK theme named `CDE` from the current palette (`~/.themes/CDE`) and
points Qt at it. With `xsettingsd` installed, running GTK applications
switch to the new colors at once; without it they pick them up when
restarted.

A `GTK_THEME` set for every desktop (for example `GTK_THEME=Adwaita` in
`/etc/environment`) would override the `CDE` theme; while `xsettingsd`
runs, CDE sessions export it empty (GTK treats that as unset), also
for programs D-Bus starts, and the value is back in other desktops.

| Toolkit | How it follows the palette |
|---|---|
| GTK 3 / GTK 4 | The `CDE` theme, announced over XSETTINGS (`dtxsettings`) |
| Qt 5 / Qt 6 | Qt's GTK platform theme, or qt5ct/qt6ct with a CDE palette |
| KDE applications | Also `~/.dt/theming/xdg/kdeglobals`, first in `XDG_CONFIG_DIRS` in CDE sessions: the palette's color groups and the Fusion style, marked immutable so the user's own kdeglobals (another desktop's colors, a Kvantum style) cannot hide them |
| Firefox, LibreWolf | The GTK theme; a marked line in `user.js` turns off libadwaita colors |
| Chromium-based browsers, Electron | Profiles on the default theme are switched to "GTK" at login |
| LibreOffice | GTK theme |
| Flatpak applications | Read-only access to `~/.themes`, icons and color schemes (`flatpak override --user`) |

## Flatpak and Snap applications

- Applications installed with Flatpak (system or `--user`) or Snap
  appear in Search and the application menu. Because the session adds
  Flatpak's and Snap's application folders whenever those tools are
  installed, a program installed **during** the session is listed
  without logging out.
- Flatpak applications get the CDE GTK theme and CDE's icons through a
  one-time `flatpak override --user` (read-only file access).

## XDG desktop portals

Sandboxed applications (Flatpak, Snap) and many regular ones use
[XDG desktop portals](https://flatpak.github.io/xdg-desktop-portal/)
for file dialogs, opening links, notifications, screenshots and
reading desktop settings.

Clanker sets `XDG_CURRENT_DESKTOP=CDE` and installs
`/usr/dt/share/xdg-desktop-portal/cde-portals.conf`:

```ini
[preferred]
default=gtk;*
```

So with `xdg-desktop-portal` and `xdg-desktop-portal-gtk` installed:

| Portal | Result in a CDE session |
|---|---|
| File chooser | GTK's dialog, drawn in the CDE colors (also from Flatpak Firefox) |
| Open URI / Open with | Your default applications |
| Notifications | Shown by the notification server (dunst in CDE colors) |
| Settings (color scheme, fonts) | GTK's settings back-end |

The session passes `XDG_DATA_DIRS` to D-Bus-activated services so the
portal finds this file. To choose other back-ends, write your own
`~/.config/xdg-desktop-portal/cde-portals.conf`, for example
`default=kde;gtk` to use KDE's file dialog.

## Checking it

```sh
# Which configuration the portal reads: restart it in verbose mode and
# look for "cde-portals.conf" and no "last-resort fallback" warnings
/usr/libexec/xdg-desktop-portal -v -r 2>&1 | grep -iE 'portals.conf|fallback'
# The theme GTK applications get
grep ThemeName ~/.dt/xsettingsd.conf
# Flatpak overrides made by Clanker
flatpak override --user --show
```
