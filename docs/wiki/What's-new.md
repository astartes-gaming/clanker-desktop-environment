# What's new

Everything Clanker adds to CDE. Every modern feature is optional at
build time or detected at run time, so on Solaris, AIX, the BSDs or an
old machine without them CDE behaves as it always did.

## Desktop and windows

![Two windows tiled side by side](../images/tiling.png)

- **Snapping and tiling.** Drag a window to a screen edge to tile it to
  that half, or to the top to maximize it. **Super+Left/Right** tiles,
  **Super+Up** maximizes, **Super+Down** restores. Side tiles stop above
  the Front Panel.
- **Monitors** that are plugged in or removed, and resolution changes,
  are handled; windows and the Front Panel stay on screen.
- **Picture wallpapers** (PNG, JPEG) on every monitor: Center, Fit, Fill
  or Stretch, in Settings > Backdrop.
- **Compositor** (picom), optional: Settings > Window > *Use Compositor*.
- **Notifications** at the top right, in the CDE colors with dunst.

## Search

![Search listing editors](../images/search.png)

The magnifier on the Front Panel, or **Super+S**: applications,
settings, open windows, files, the web and a calculator. Flatpak and
Snap applications are listed, including ones installed during the
session.

## Applications in the CDE colors

- Settings > Color > *Apply colors to GTK and Qt applications*: GTK,
  Qt/KDE, Firefox, Chromium-based browsers, Electron, LibreOffice and
  Flatpak applications follow the palette. With `xsettingsd`, running
  GTK applications change color at once.
- Settings > Session > *Icons*: CDE's icons in GTK applications and the
  menu.
- Optionally Xfce's Thunar, Mousepad and xfce4-terminal, or KDE
  applications, integrated into the CDE session.
- XDG desktop portals choose GTK's back-ends in CDE sessions, so
  Flatpak file dialogs work and match the palette. See
  [[Flatpak, portals and theming]].

## Front Panel

- A system tray for applications' tray icons.
- The busy light above Exit opens a task manager.
- Settings > Front Panel chooses what each button opens and edits the
  drawers.
- Optional auto-hide.

## Touch, accessibility and laptops

- Touchscreen: a long press is a right click, two fingers scroll.
- On-screen keyboard button; sticky, slow and bounce keys, mouse keys,
  a large pointer (Settings > Accessibility).
- Touchpad settings: tap to click, natural and two-finger scrolling,
  disable while typing, speed.
- Brightness, volume and mute keys; the screen locks before suspend.

## Settings and session

![Settings](../images/settings.png)

- Panels for **Network** (NetworkManager), **Bluetooth** (BlueZ),
  **Updates** (PackageKit, apt, dnf, zypper, pacman, Gentoo's emerge,
  BSD tools; **Update Desktop from Source** pulls, rebuilds and
  reinstalls a desktop installed from a git checkout),
  **Autostart**, **Displays**, **Region**, **Users** and more.
- **Lock Screen**, **Suspend**, **Restart...** and **Shut Down...** in
  the Workspace menu.
- `org.freedesktop.ScreenSaver` (players keep the screen awake) and
  `org.freedesktop.FileManager1` ("Show in folder").
- Logins on current Linux-PAM, logind, the user D-Bus, XDG autostart
  and `graphical-session.target`; the user's SELinux context on Fedora.
- The session keeps your system language even where CDE has no
  translation for it, so UTF-8 window titles stay whole.
- **Wayland**: CDE in a rootful Xwayland inside cage, labwc or sway.

![The Workspace menu](../images/workspace-menu.png)

## Logging in

![dtlogin on Arch Linux](../images/login.png)

dtlogin works on current distributions, or pick **CLDE** in SDDM, GDM
or LightDM.

## Security

- Temporary-file races, privilege-drop bugs, heap overflows and
  use-after-free bugs fixed throughout.
- dtappgather no longer runs as root.
- ToolTalk, the session manager and dtlogin listen only locally; XDMCP
  is off by default.
- Hardened builds: stack protection, `_FORTIFY_SOURCE`, full RELRO.

## Portability fixes from cross-distribution testing

- openSUSE builds out of the box: Clanker ships the Motif cursor
  bitmaps openSUSE leaves out, and finds `libpng16` with pkg-config.
- Fedora with SELinux enforcing: correct session context.
- Live GTK recoloring no longer stops after 10 seconds.
