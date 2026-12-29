# Compatibility

What has been tested, on what, and how it went. All tests ran in QEMU
VMs (KVM, 2 GB RAM, QEMU's standard VGA, so no GPU acceleration),
driven by [[Testing with VMs]]. "Window" means a visible window of the
program appeared and stayed open.

## Distributions

| Distribution | Builds | dtlogin and session | Self-test | Notes |
|---|---|---|---|---|
| Debian 13 (trixie) | ✅ | ✅ | ✅ all pass | Reference system |
| Fedora 44, SELinux enforcing | ✅ | ✅ | 58 pass, 2 fail | Failures: missing polkit/`xprop` in the minimal image, and a tiled window covering the button the test clicks (both fixed or documented since) |
| Arch Linux | ✅ | ✅ | 66 pass, 1 fail | Failure: no polkit in the cloud image |
| openSUSE Tumbleweed | ✅ (out of the box since the bitmap and libpng fixes) | ✅ | 54 pass, 6 fail | Failures: no touchpad test tools, PNG colors (fixed), polkit, tiling |
| Gentoo (systemd) | ✅ (binary packages) | ✅ with the Xorg `dummy` driver | not completed | The cloud kernel has no DRM driver for QEMU's display |

Self-test failures listed here are the test images' missing optional
packages or the test itself unless stated otherwise; see
[[Troubleshooting]].

## Login and display managers

CDE installs a session entry, `/usr/share/xsessions/cde.desktop`
(`DesktopNames=CDE`), so any display manager that reads X sessions offers
"CLDE". Tested on Debian 13 with real reboots: each display manager set to
log `tester` in automatically, then checked from inside the session
(dtsession and dtwm running, `XDG_CURRENT_DESKTOP=CDE`, an active logind
session of type x11, the session D-Bus, `graphical-session.target`, the
locale kept), then the greeter shown with autologin off.

| Display manager | Autologin into CDE | Greeter | Notes |
|---|---|---|---|
| dtlogin (CDE's own) | — (no autologin) | ✅ | The classic CDE login screen |
| LightDM (GTK greeter) | ✅ 10/10 | ✅ | |
| SDDM | ✅ 10/10 | ✅ "CLDE" in the Session menu | |
| GDM 3 (X11) | ✅ 10/10 | ✅ | GDM takes the session from AccountsService; Wayland must be off (CDE is X11) |
| LXDM | ✅ 10/10 | ✅ | |
| greetd + tuigreet | ✅ 9/10 | ✅ | Started through `startx`, so logind calls the session "tty", not "x11"; everything else works |

![The greeters: LightDM, SDDM, LXDM, greetd/tuigreet, GDM and dtlogin](../images/display-managers.png)

Switching display managers on a running system: after changing the
`display-manager.service` link, run `systemctl daemon-reload` before
rebooting. Without it, systemd 257 aborted at shutdown in our tests (an
assertion in `service_sigchld_event`) and the machine hung.

## Graphics

Debian 13 VM, QEMU's standard VGA, so everything is drawn in software by
Mesa (llvmpipe for OpenGL 4.5, lavapipe for Vulkan 1.4). On real
hardware the same programs use the GPU; CDE doesn't get in the way of
either API.

| Test | Result |
|---|---|
| `glxgears` (OpenGL) | ✅ about 6300 frames per second in software |
| `vkcube` (Vulkan) | ✅ draws its cube. Its window has no name or class, so dtwm titles it `*****` (CDE's way of showing an unnamed window) |
| ClassiCube (OpenGL game) | ✅ 87 frames per second in software |

![vkcube running under dtwm](../images/vulkan.png)

## Applications

Each program was started in a logged-in CDE session (Debian 13), and
counted as working when its window appeared and was still open five
seconds later. GTK and Qt programs were drawn in the CDE palette
(Settings > Color > "Apply colors to GTK and Qt applications").

| Program | Toolkit | Result |
|---|---|---|
| Firefox ESR | GTK | ✅ |
| Chromium | GTK | ✅ |
| Thunderbird | GTK | ✅ |
| LibreOffice Writer | VCL (GTK 3) | ✅ |
| GIMP 3 | GTK 3 | ✅ |
| Inkscape 1.4 | GTK 3 | ✅ |
| Geany | GTK 3 | ✅ follows palette changes live |
| Evince | GTK 3 | ✅ |
| Transmission | GTK | ✅ |
| VLC | Qt 5 | ✅ |
| OBS Studio | Qt 6 | ✅ |
| Kdenlive | Qt 6 / KDE | ✅ |
| Krita | Qt 5 / KDE | ✅ |
| Kate | Qt 6 / KDE | ✅ |
| Dolphin | Qt 6 / KDE | ✅ |
| Okular | Qt 6 / KDE | ✅ |
| KeePassXC | Qt 5 | ✅ |
| Audacity | wxWidgets (GTK 3) | ✅ |
| Blender | its own (OpenGL) | ✅ |

![GIMP, Blender, LibreOffice, OBS Studio, Inkscape and Chromium in CDE](../images/apps.jpg)

## Games

Free and open source games, from Debian's archive and Flathub, in a
CDE session with software rendering (see Graphics).

| Game | From | Result |
|---|---|---|
| SuperTuxKart | Debian | ✅ |
| SuperTux | Debian | ✅ |
| Luanti (Minetest) | Debian | ✅ |
| Battle for Wesnoth | Debian | ✅ |
| OpenTTD | Debian | ✅ |
| Hedgewars | Debian | ✅ |
| Neverball | Debian | ✅ |
| Pingus | Debian | ✅ |
| Extreme Tux Racer | Debian | ✅ |
| X-Moto | Debian | ✅ |
| Teeworlds | Debian | ✅ |
| Warzone 2100 | Debian | ✅ |
| Freeciv | Debian | ✅ |
| ScummVM | Debian | ✅ |
| Frozen Bubble | Debian | ⚠️ exits at start when there is no sound card (the test VM had none); not a CDE problem |
| The Powder Toy | Flathub | ✅ |
| Mindustry | Flathub | ✅ |
| ClassiCube | built from source | ✅ (not on Flathub) |

![SuperTux, Wesnoth, Neverball, Hedgewars, Mindustry and ClassiCube in CDE](../images/games.jpg)

## Classic Motif and X11 applications

Programs from CDE's own era (Motif, Xaw), from Debian's archive:

| Program | Era / toolkit | Result |
|---|---|---|
| NEdit | 1990s, Motif | ✅ |
| DDD | 1990s, Motif | ✅ (asks for gdb when it isn't installed) |
| Grace (xmgrace) | 1990s, Motif | ✅ |
| mgdiff | 1990s, Motif | ✅ |
| xfig | 1985, Xaw | ✅ |
| xpdf | 1990s, Motif | ✅ |
| xterm, xclock, xcalc, xeyes, xload, xedit, xman | X11R4-era Athena | ✅ |
| Text Editor (dtpad), Calculator (dtcalc), Icon Editor (dticon), Calendar (dtcm), Mailer (dtmail), Terminal (dtterm), File Manager (dtfile), Help Viewer (dthelpview), Settings (dtstyle), App Builder (dtbuilder), Info Viewer (dtinfo) | CDE's own | ✅ |

The Motif programs take their colors and fonts from the CDE palette,
as they did on a 1990s workstation.

![Grace, NEdit, Calendar, Calculator, xclock and xeyes](../images/classic-apps.png)

The X11 *xephem*, *Xbae* and *plan* are no longer in Debian 13 and were
not tested.

## Flatpak and portals

| Check | Result |
|---|---|
| Flatpak applications in Search and menus, installed before login | ✅ |
| Flatpak installed during the session, then a new login | ✅ the Flatpak directories are in `XDG_DATA_DIRS` as soon as `flatpak` is installed |
| `XDG_DATA_DIRS` reaches D-Bus activated services (portals) | ✅ |
| xdg-desktop-portal reads `cde-portals.conf` | ✅ since it is named in lower case (it used to fall back to GTK with a warning per portal) |
| GTK theme in the CDE palette, live | ✅ xsettingsd keeps running when started from Settings > Color, and running GTK programs follow palette changes |
| Flatpak programs see the CDE theme | ✅ (read-only override) |

![Geany following the Golden palette without restarting](../images/live-theming.png)

## Wayland and Xwayland

CDE is an X11 desktop. On Wayland it runs in a rootful Xwayland, a
whole X screen in one window: the "CLDE (Xwayland)" session
(`dtwayland`) starts cage, labwc or sway with Xwayland filling the
screen. Started from inside a Wayland desktop, it opens Xwayland there
as a window instead.

Tested on Debian 13 with Xwayland 24.1 in a headless sway 1.10,
without a GPU (software rendering):

| Check | Result |
|---|---|
| Session in a rootful Xwayland: dtsession, dtwm, Front Panel, File Manager, Help Viewer | ✅ same as on Xorg |
| `dtwayland` with sway, when neither cage nor labwc is installed | ✅ Xwayland fills the output; sway ends with the session |
| Older Xwayland (22.1: no `-decorate`, no `-nokeymap`) | ✅ those options are left out. Before, `dtwayland` stopped with "Xwayland exited" |
| Xwayland older than 22.1 | ❌ can't show an X screen in a window; `dtwayland` says so |
| Lock screen, then the Xwayland window (the X screen) is resized | ✅ the cover follows the new size (#225). Before, the desktop showed around it |
| Keyboard layout from Settings > Input | ✅ passed to the compositor (`XKB_DEFAULT_*`), and Xwayland keeps it (`-nokeymap`, Xwayland 23.1 or newer) |
| Copy and paste between CDE programs | ✅ |
| RandR | ⚠️ one output, `XWAYLAND0`, with made-up modes up to 5120x2880. Window size and monitors are up to the compositor |
| XTEST, XINERAMA, MIT-SHM, RENDER, MIT-SCREEN-SAVER, XKEYBOARD | ✅ present |
| DPMS | ⚠️ not in Xwayland; the compositor powers the monitors down |

Limitations of a rootful Xwayland, which CDE can't change:

- **Copy and paste with Wayland programs outside the CDE window does
  not work.** The compositor connects the two clipboards only for
  rootless Xwayland. Inside a cage, labwc or sway session started by
  `dtwayland`, everything runs in CDE, so this doesn't come up.
- **Locking protects only the X screen.** In a window on another
  Wayland desktop, the rest of that desktop stays usable. Lock it with
  that desktop's own locker.
- **Idle time is counted only inside the X screen.** In a window, work
  in Wayland programs outside it counts as idle, so CDE's screen saver
  can start while you are busy elsewhere.
- **HiDPI:** the compositor scales the X screen, so it is the right
  size but less sharp. `Xwayland -hidpi` gives sharp but small text,
  and `dtscale` can't tell the monitor's real size there.
- **Shortcuts of the outer desktop come first** when CDE is in a
  window. In cage and in `dtwayland`'s sway there are none.

### CDE programs on another Wayland desktop

On GNOME, KDE Plasma or Sway, CDE programs run through that desktop's
own rootless Xwayland and its window manager. Tested with `dtcalc`,
`dtpad` and `dtterm` on a rootless Xwayland: they start and map their
windows. Without the CDE session:

- CDE's fonts (`-dt-interface ...`) aren't on that Xwayland's font
  path, so programs print "Cannot convert string" warnings and use
  `fixed`. To use them, run `xset +fp /usr/dt/etc/cde/fontaliases`
  (or the `fontaliases` folder under your CDE prefix). Do it again
  whenever the desktop restarts Xwayland.
- There are no CDE palettes or ToolTalk, so programs run in their plain
  Motif colors, standalone.
- The RandR output can report a size of 0 mm, so `dtscale -auto` gives 1.
