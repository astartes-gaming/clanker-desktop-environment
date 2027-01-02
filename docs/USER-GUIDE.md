# CLDE (Clanker Desktop Environment) — User Guide

CLDE, the Clanker Desktop Environment, is CDE, the classic UNIX desktop, with what a desktop needs
today. This guide explains how to use it. For building and installing,
see the [README](../README.md).

- [The desktop at a glance](#the-desktop-at-a-glance)
- [The Front Panel](#the-front-panel)
- [Settings](#settings)
- [Windows](#windows)
- [Touchscreens and tablets](#touchscreens-and-tablets)
- [Accessibility](#accessibility)
- [Colors and themes](#colors-and-themes)
- [Using Xfce applications](#using-xfce-applications)
- [Laptops](#laptops)
- [Session options (~/.dtprofile)](#session-options-dtprofile)
- [Files Clanker keeps in your home folder](#files-clanker-keeps-in-your-home-folder)
- [Troubleshooting](#troubleshooting)

## The desktop at a glance

- **Front Panel**: the bar at the bottom of the screen. It starts
  applications, switches workspaces, shows the system tray, and locks or
  ends the session.
- **Workspaces**: four desktops (One to Four), switched with the
  buttons in the middle of the Front Panel.
- **Finding an application**: press and release the **Windows key**
  (the application menu opens above the Front Panel; the key again,
  Escape or a click elsewhere closes it), or Workspace menu >
  **Applications...**, **Alt+F2**, or the Applications drawer's **Find
  Application**. Type part of a name (or what it does: "browser",
  "music"), use Up and Down, and press Enter. Text that matches no
  application runs as a command. The menu has the same entries and
  categories as other desktops' menus (Accessories, Development,
  Education, Games, Graphics, Internet, Multimedia, Office, Settings,
  System, Other), listed on its left: click one, or press Left and
  Right while the search box is empty. CDE's own applications are
  filed there too. It lists what is installed, Flatpak and Snap
  applications included, and follows installs and removals within a
  couple of seconds, even while it is open; an entry whose program
  is gone is left out. Every entry shows its icon, found the way other
  desktops find it (icon themes, /usr/share/pixmaps); icons that come
  only as SVG are converted once with `rsvg-convert` or ImageMagick
  when either is installed (`apt install librsvg2-bin`).
- **Windows key shortcuts**: **Windows+E** Home folder, **Windows+R**
  Run, **Windows+T** Terminal, **Windows+A** Application Manager,
  **Windows+I** Settings, **Windows+L** Lock, **Windows+P** displays
  (extend, mirror, one screen), **Windows+V** clipboard history,
  **Windows+S** Search,
  **Windows+arrows** tile
  windows (dtwm). `DT_NO_SUPERKEY=1` in `~/.dtprofile` stops the key
  on its own from opening the menu.
- **Application Manager**: type in its **Search** box at the bottom to
  show only the applications (and the groups holding them) whose
  names contain the text. Applications dropped on its top level go into
  **My_Applications** (the group with a person in front of a window,
  kept in `~/.dt/appmanager/My_Applications`).
- **Adding an application to a drawer**: click **Install Icon** at the
  top of an open drawer and choose the application (Enter or a
  double-click), or drag one from the application menu or the
  Application Manager onto **Install Icon**. The chooser opens on
  **Recommended**: the installed applications of the drawer's kind
  (mail programs, browsers and chat over Mail; calendars over the
  calendar; file managers over the home folder; editors and terminals
  over the text editor...). Application icons of any size are fitted
  to the drawer (a copy is kept in `~/.dt/icons/scaled`).
- **Which application a button opens**: the first time you click the
  calendar, home folder, text editor or mail button while other
  programs of that kind are installed, a list asks which one it should
  open, CDE's own included; the answer is kept. Settings > Front Panel
  changes it later (**Reset** there asks again). `off` on a line of
  its own in `~/.dt/panel-apps` turns the question off.
- **Screenshots**: **Print** saves the whole screen, **Alt+Print** the
  active window, as a PNG in your Pictures folder (with scrot, maim,
  ImageMagick or xwd, whichever is installed).
- **Notifications** from applications (mail, downloads, chat, low
  battery) appear at the top right, in your palette when
  [dunst](https://dunst-project.org) is installed (`apt install
  dunst`); with Xfce applications chosen, Xfce's notifications are
  used. Otherwise the first installed notification program runs.
  `~/.config/dunst/dunstrc` of your own is used as is. `DT_NOTIFY` in
  `~/.dtprofile` picks another program, `DT_NO_NOTIFY=1` none.
- **Volume and brightness keys** show the new level in a small popup.
- **Clipboard history**: **Windows+V** lists what you copied recently;
  pick an entry to paste it. It uses CopyQ, Diodon, Clipman, ClipIt
  or Parcellite, whichever is installed (`apt install copyq`), started
  at login. Copied text also survives closing the program it came
  from. `DT_NO_CLIPBOARD=1` turns this off.
- **Workspace menu**: right-click the desktop for applications, Lock
  Screen, Suspend, Restart and Shut Down.
- **Settings**: everything you can change (it was called Style Manager in
  CDE). Open it from the Front Panel's Settings button.
- **File Manager**, **Text Editor**, **Terminal**, **Calendar**,
  **Mail**, **Help**: CDE's own applications, or Xfce's if you choose
  (see [Using Xfce applications](#using-xfce-applications)).
- **Open Terminal Here**: right-click a folder in the File Manager and
  choose *Open Terminal Here* for a Terminal that starts in that folder.
- **Eject**: right-click a USB drive, memory card or disc (its folder
  under `/media` or `/run/media`) in the File Manager and choose
  *Eject*; inside the drive's folder it is also in the File menu and the
  right-click menu of the empty area. Windows showing the drive move to
  the folder above it, the data is written out, and the drive is
  unmounted, then powered off (USB) or opened (discs, with `eject`), so
  it can be pulled out. If a program still uses it, a dialog names the
  program (with `fuser` or `lsof` installed). Needs `udisksctl`
  (udisks2); without it, or on other systems than Linux, the item is
  not shown.
- **Web addresses in the Terminal**: hold Ctrl and click an address
  (`https://`, `http://`, `ftp://`, `file://`, `mailto:` or `www.`) to
  open it in your browser (through `xdg-open`).
- **Find in the Terminal**: *Edit > Find...* (Ctrl+Shift+F) searches the
  scrollback and the screen. *Find Previous* (or Return) looks upwards,
  *Find Next* downwards; the match is scrolled into view and selected.
  How far back it can look is set by the saved lines (`dtterm -sl 5000`).
- **File Manager keys**: Ctrl+L puts the cursor in the path bar with the
  path selected (type a folder and press Return; File > Go To... still
  opens the Go To dialog), Ctrl+A selects all files (click a file first,
  so the file area has the focus), Backspace or Alt+Up goes to the
  parent folder, Home and End go to the first and last item, and typing
  a name's first letters jumps to it. Alt+Left and Alt+Right (also
  File > Back and Forward, and the mouse's side buttons) go back and
  forward through the folders that window has shown. Ctrl+1, Ctrl+2 and Ctrl+3 (also
  View > Icons, Small Icons, Details) switch how the folder is shown.
  The status line shows the selection's size and the free disk space.
- **Warnings**: a notification tells you when your home folder's disk
  or `/` has less than 1 GB free (or is 98% full), and when a laptop's
  battery falls to 10% and to 5% while unplugged. `DT_NO_WATCH=1` in
  `~/.dtprofile` turns them off.
- **Open Recent**: the Text Editor's File menu lists the last ten files
  you opened (kept in `~/.dt/dtpad-recent`, readable only by you; files
  in temporary folders are left out).
- **Save As**: the Text Editor proposes the current file's name and
  folder, so you only change what differs (UNTITLED for a new file).
- **Auto Indent**: in the Text Editor, Return starts the new line at
  the indent of the one above. Turn it off in the Options menu (for
  prose, or when pasting); `Dtpad*autoIndent: False` makes off the
  default. Ctrl+G goes to a line number.

## Starting up

To install, use a package from the project's releases page (`.deb`
for Debian and Ubuntu, `.rpm` for Fedora, or a tarball), or build it
yourself; the README explains both.  Afterwards, choose "CLDE" on your
login screen (it was called "CDE" before).

While the desktop starts, a splash screen shows the C(L)DE logo, the
desktop's name and a moving bar on a night-sky background, with the
copyright notice below; it disappears when the window manager takes
over. Displays with 256 colors or fewer, and `DT_HELLO_CLASSIC=1` in
`~/.dtprofile`, keep the classic blue screen.

### The login screen and services on any init system

`make install` also copies service files for the CDE login screen
(dtlogin), the Calendar server (rpc.cmsd) and the ToolTalk database
server (rpc.ttdbserver) for your init system, to
`/usr/dt/config/<init>`: systemd, SysV init (Debian/Devuan sysvinit,
Slackware), OpenRC (Gentoo, Alpine), runit (Void), s6-rc and dinit
(Artix, Chimera), the BSDs' rc.d and Solaris/illumos SMF.  It never
turns them on: the README in that folder gives the two or three
commands.  `./configure --with-init=openrc` (or `sysv`, `runit`, `s6`,
`dinit`, `bsd`, `smf`, `systemd`, several with commas, or `none`)
picks another set than the build computer's own, and
`--with-init-dir=/etc/init.d` puts it straight where the system looks.
The rpc servers and CDE sessions need rpcbind (portmap on OpenBSD)
running.

### The original CDE name and logo

To get back the original "Common Desktop Environment" name and CDE
logo, open Settings > Session, double-click **Name and logo**, and
choose *Classic CDE*. The startup screen uses it from your next login.
Settings then asks for the administrator password to change the login
screen too: its logo, and the session's name in other login screens'
lists ("CDE" instead of "CLDE"), which also becomes the default for
every user without a choice of their own. If you cancel, only your
own startup screen changes. Choose *CLDE* to go back.

The same from a terminal:

- `dtbranding`: show the choice in effect.
- `dtbranding cde` or `dtbranding clde`: your own choice.
- `dtbranding --default`: drop your choice, so the system's applies.
- `sudo dtbranding --system cde` (or `clde`): the login screen, the
  session list, and the default for everyone. Reinstalling keeps it.

Only the name and logo change; programs, folders and settings stay
the same either way.

### Your own startup logo

Settings > Session > **Startup logo** > *Your own image...* puts a
picture of yours on the startup screen (PNG, XPM or JPEG, up to 256 by
256 pixels). Settings keeps a copy as `~/.dt/startup-logo.png` (or
`.xpm`, `.jpg`), so the original can move. *The desktop's* goes back
to the CLDE or CDE logo. It is yours only: the login screen and other
users keep theirs.

### A clock on the login and lock screens

Settings > Session > **Login and lock screen picture** > *A square
analog clock* shows the time, on a face like the Front Panel clock's,
where the logo was: on your lock screen at once, and on the login
screen once Settings has asked for the administrator password (or
after `sudo dtbranding --system-picture clock`). *The logo* puts the
logo back. From a terminal: `dtbranding --picture clock` (or `logo`)
for your lock screen. The clock redraws once a minute and only while
it is on screen.
### Trying a new version without logging out

After installing a new version, **Test Session** (in the application
menu under System, or `dtnested` in a terminal) opens the installed
desktop in a window, as a login screen would start it.  It needs
Xephyr (`sudo apt install xserver-xephyr` on Debian and Ubuntu,
`xorg-x11-server-Xephyr` on Fedora, `xorg-server-xephyr` on Arch).

- The test session has its own home folder,
  `~/.cache/dtnested/home`, kept between runs; `dtnested --fresh`
  starts from an empty one that is removed afterwards.  Your own files
  and settings are not touched.
- It has its own message bus and does not register with your
  session's systemd user manager; sound plays through your session.
- `dtnested -s 1600x900` picks the window size (default: three
  quarters of your screen); the window can be resized.
- Ctrl+Shift inside the window grabs or releases the keyboard and
  mouse.  Log out inside it, or close the window, to end it.

## The Front Panel

| Part | What it does |
|---|---|
| Clock, calendar, Home Folder, Text Editor, Mail | Start those applications. Click the small arrow above a button to open its drawer; it closes when you start something from it, click the arrow again, or click the desktop. |
| Lock (padlock) | Locks the screen. |
| Search (below the lock) | Search applications, settings, windows, files and the web; calculate; run a command (see [Search](#search)). Accessibility is in the Settings drawer. |
| Workspace buttons | Switch workspaces. Double-click a name to rename it (Ctrl+A selects the whole name, Escape cancels). |
| Light above Exit | Blinks while an application starts. Click it to open the **Task Manager**. |
| Exit | Logs out. |
| Printer, Settings, Applications, Help, Trash | Start those. |
| Settings drawer (arrow above Settings) | Volume up and down, mute, screen brightness up and down, the sound settings (pavucontrol, alsamixer… whichever is installed), and Accessibility. |
| System tray (right end) | Icons of running applications (network, sound, chat, …). Click or right-click them as usual. |

**Moving the panel**: drag it by the handles at either end. It reserves
its screen edge only while it sits on one.
Settings > Front Panel > **Position** puts it at the top or bottom of
the primary monitor at every login, or leaves it where you dragged it.

**Hiding the panel**: Settings > Front Panel > **Hide automatically**.
The panel slides off its edge (top or bottom) a moment after the pointer
leaves it, unless a drawer or menu is open, and comes back when the
pointer touches that edge. While hidden it doesn't reserve the edge, so
maximized windows use the whole screen.

**Choosing what a button opens**: Settings > Front Panel. Select a
button, press **Change...**, and pick an installed application or type
a command. **Reset** puts the original back.

**Drawers**: in the same window, each button is followed by the items
of its drawer.

- **Add to Drawer...** adds an application to the selected button's
  drawer. A button without a drawer gets one. Type part of the name to narrow the
  list of installed applications, then press Enter.
- **Remove** takes an item out of a drawer. Items that came with the
  desktop are only hidden: select them and press **Reset** to bring
  them back.
- You can also drop an application's icon on a drawer's **Install
  Icon** area, as in CDE.

**Task Manager**: the light above Exit opens the first task manager
installed: xfce4-taskmanager, lxtask, the MATE, GNOME or KDE system
monitor, or qps. Without one, it shows `htop` or `top` in a terminal.
`DT_TASKMANAGER` in `~/.dtprofile` picks another command.

**System tray**: works with any application that uses the standard X11
tray (XEMBED). If another tray program is already running, it keeps the
icons. `DT_NO_SYSTRAY=1` turns the tray off.
To have the tray icons outside the Front Panel, each in a tile of its
own on the desktop as in GNUstep and Window Maker, put
`Dtwm*systemTrayMode: tiles` in `~/.Xdefaults` and restart the
Workspace Manager (Workspace menu → Restart Workspace Manager); `panel`
puts them back. The tiles stand in a column at the top right corner
(`Dtwm*systemTrayTilePosition: topLeft`, `bottomLeft` or `bottomRight`
for another corner; `Dtwm*systemTrayTileSize: 48` for bigger tiles),
show on every workspace and stay above windows. Drag a tile by its
edge, or anywhere with Alt held, to move it: each application's tile
goes back there next time (kept in `~/.dt/dtwm-traytiles`).

**Mouse wheel**: scrolls whatever is under the pointer in CDE
applications: Help windows, File Manager, and dialogs and panels with a
scroll bar, not only text boxes and lists. Shift with the wheel moves a
page; tilting the wheel (or a sideways touchpad swipe) scrolls sideways.
`DT_NO_WHEEL_SCROLL=1` in `~/.dtprofile` goes back to Motif's own
behaviour (only text, lists and scroll bars).

## Settings

| Button | What you set there |
|---|---|
| Color | The palette (colors of everything), and whether GTK and Qt applications follow it |
| Font | The size of the desktop's text |
| Backdrop | The wallpaper, including your own pictures (Center, Fit, Fill, Stretch) |
| Keyboard, Mouse, Beep | Repeat rate, pointer speed, touchpad (tap to click, natural scrolling, …), sound |
| Screen | Screen saver and lock timing |
| Window | Focus behaviour, and the optional compositor |
| Startup, Autostart | What the session restores, and applications started at login |
| Front Panel | What each button opens, and the drawers (see above) |
| Session | Options in `~/.dtprofile` (below), Xfce or KDE applications, the terminal, games in Gamescope (when installed), and where browsers and Electron programs keep saved logins (KWallet or GNOME Keyring, to match your other desktop) |
| Accessibility | Sticky, slow and bounce keys, mouse keys, large pointer, on-screen keyboard at login |
| Shortcuts | Your own keyboard shortcuts: **Add...**, press the keys (with Ctrl, Alt or Super, or a function key), type the command. They work in every application, also with xfwm4. The desktop's own shortcuts are listed below yours; one of yours with the same keys replaces it (e.g. your own Windows+E). Kept in `~/.dt/shortcuts.dtwmrc`. |
| Input | Keyboard layouts (add, remove; **Windows+Space**, Alt+Shift or Ctrl+Shift switches between them), Caps Lock as Ctrl or Escape, a Compose key for accents |
| Controllers | Game controllers that are connected (with their battery when reported): **Test...** (jstest-gtk), **Buttons and Mouse...** (AntiMicroX: use a controller as a mouse and keyboard, remap buttons), **Pair...** (Bluetooth) |
| Sound | Output and input devices: pick the one in use, volume, mute, the mixer (PipeWire or PulseAudio) |
| Displays | Monitors: extend, mirror, only one, primary, **Arrange...** (resolution, rotation, position); remembered per set of monitors. **Night light**: warmer colors in the evening, easier on the eyes; **Night Hours...** and **Warmth...** set when and how warm (with gammastep or redshift if installed, else the monitors' gamma). **Scale...**: larger text, icons and controls for high-resolution screens; 100% unless you choose another size or *Automatic* (from the monitor's size). GTK and Qt programs scale to match at the next login |
| Borders | Window frames: which title bar buttons (minimize, maximize, close), border width (thicker is easier to grab) |
| Search | What the Front Panel's **Search** finds (below) |
| Users | Your account: password, full name, picture (`~/.face`, shown by login screens); **Other Users...** opens the system's user tool |
| Region | Language, and separately date/time, number, currency and paper formats (from the next login, kept in `~/.dt/region`); time zone; setting the clock from the Internet |
| Drives | USB drives, memory cards and discs: mount them when inserted, open a File Manager window, notify. Programs on them are never run |
| Network, Bluetooth, Updates | Wi-Fi; **VPN...** (turn VPN and WireGuard connections on and off), **Airplane Mode** (all radios off, or back on); Bluetooth devices; system updates (shown when the system supports them). With [topgrade](https://github.com/topgrade-rs/topgrade) installed, Updates also has **Update Everything**: Flatpak, Snap, firmware and more. When the desktop was installed with `make install` from a git checkout, **Update Desktop from Source...** shows the new changes, then pulls, rebuilds (at low priority, sized to the memory) and reinstalls it; `dtupdate` does the same from a terminal |

Changes take effect at once, except the Session options, which are used
at the next login.

## Search

The magnifier button on the Front Panel, or **Windows+S**, opens
**Search**, like Spotlight or KRunner. (The magnifier is where the
Accessibility button was; Accessibility is now in the Settings drawer
and in Settings.) Type, then pick a row with Up/Down and Enter:

- **Applications**, by name, what they are ("browser") or keywords.
- A **calculation**: `2*(3+4)` shows `= 14`; Enter copies the result
  (with `xclip` or `xsel` installed; otherwise it goes in the field).
  **Units** too: `10 km in mi`, `100 f to c`, `2 gb to mib`,
  `5 lb to kg` (length, mass, volume, data, time, speed, temperature).
- **Settings pages** by what they set ("wallpaper", "wifi", "layout").
- **Open windows**, by title: Enter switches to it.
- **Recent files**, and **files and folders by name**, searched in the
  background: with KDE's Baloo index, plocate or locate when present,
  otherwise the home folder five levels deep (hidden folders skipped).
- **Search the web** with your engine (DuckDuckGo, Google, Bing,
  Startpage, Brave Search, Ecosia, Qwant, Wikipedia).
- **Run** what you typed, when it starts with a program.

Settings > Search turns each of these on or off, and sets the engine,
the file search tool and how many rows show. The button again, Escape,
or clicking elsewhere closes it. It is `dtappfind -search`; the
settings are in `~/.dt/search`.

## Windows

- **Title bar buttons**: on the right, minimize, maximize and **close
  (X)**, as on other desktops; the button on the left opens the window
  menu.
- **Tiling**: drag a window to the left or right edge to fill that half,
  to the top to maximize. **Super+Left/Right** tiles, **Super+Up**
  maximizes, **Super+Down** restores. **Super+Shift+Up/Down** fills the
  top or bottom half; **Super+Ctrl+Left/Right** fills the top-left or
  top-right quarter and **Super+Ctrl+Shift+Left/Right** the bottom ones.
  Double-click a title bar to maximize.
- **Tabs**: several windows can share one frame as tabs, for example
  terminals or File Manager folders. **Group Into Tabs** in the window
  menu (Alt+Space) gathers the open windows of the same application on
  this workspace; dragging a window's title bar onto another window's
  title bar adds it to that window's tabs. The title bar then shows one
  tab per window: click a tab, or press **Super+PageDown/PageUp**, to
  switch. Moving or resizing the group moves them all; closing a window
  closes only its tab. **Ungroup Tabs** separates them again. Works
  with any application.
- **Window positions**: an application's window opens where you last
  closed it (unless it chooses its own place, or another of its windows
  is open). Kept in `~/.dt/dtwm-positions`; `Dtwm*rememberPositions:
  False` in `~/.Xdefaults` turns it off. At logout the session also
  keeps each window's place, size and minimized state, also for KDE and
  Xfce programs that restart with the session (Konsole, Kate, Thunar...).
- **Switching windows**: hold **Alt** and press **Tab** to see the open
  windows; each Tab moves down (Shift+Tab up), releasing Alt switches,
  Escape cancels. A quick Alt+Tab goes back to the previous window.
  (With xfwm4, xfwm4's own switcher does this.)
- **Minimized windows** become icons that show the application's own
  picture, also for GTK and Qt applications (Kate, Dolphin, Thunar,
  Mousepad...). To use another picture, put e.g.
  `Dtwm*kate*useClientIcon: False` and `Dtwm*kate*iconImage:
  /path/to/icon.pm` in `~/.Xdefaults`.
- **Window menu**: the button at the left of each title bar (or
  **Alt+Space**): maximize, minimize, move, resize, always on top, move
  to another workspace, close.
- **Window manager**: when xfwm4 (Xfce's window manager) is installed it
  manages the windows, with CDE-style frames and window menu in your
  palette. Without it, or with `DT_WINDOW_MANAGER=dtwm`, CDE's dtwm
  does everything as before. Settings > Session > *Window manager*
  switches between them (next login), and also offers, when installed:
  - **KWin** (KDE's window manager, X11 version): its own frames for now.
  - **i3** (tiling): windows fill the screen side by side; the Front
    Panel and dialogs float. Without an i3 configuration of your own, a
    CLDE one is written to `~/.dt/i3/config` (Super+Return opens a
    terminal, Super+arrows move the focus, Super+1..4 change workspace;
    log out with the Front Panel's Exit button). Edit it, or make
    `~/.config/i3/config`, which is then used instead.

## Multiple monitors

- **Plugging in a monitor** turns it on at once, to the right of the
  others, as on other desktops. Change the arrangement once and it is
  remembered for that set of monitors: plugging the same ones in again
  (or logging in with them) brings it back. Unplugging a monitor moves
  its windows, and the Front Panel if it was there, to the others.
- **Windows+P** switches between *Extend* (side by side), *Mirror* (the
  same picture everywhere, for projectors), *Built-in display only* and
  *External display only*, showing which in a notification.
- **Displays** in the application menu (Settings) opens the display
  settings of KDE, Xfce or LXQt, lxrandr or arandr, whichever is
  installed, for resolution, refresh rate, rotation, position and the
  primary monitor; the result is remembered as above.
- The **Front Panel** starts on the primary monitor, at its bottom
  middle. Window tiling, maximizing and the wallpaper work per monitor.
- With [autorandr](https://github.com/phillipberndt/autorandr) set up
  (`~/.config/autorandr`), its profiles are used instead.
  `DT_NO_DISPLAYS=1` in `~/.dtprofile` leaves the monitors alone.

## Games

- Steam, Lutris, Heroic and other games are in the application menu
  under **Games**.
- **Gamescope**: with [gamescope](https://github.com/ValveSoftware/gamescope)
  installed, Settings > Session > **Games** can start the games in the
  menu inside it, at the size and refresh rate of the monitor the
  pointer is on. Gamescope gives a game its own compositor: FSR
  upscaling, a frame limiter and tear-free fullscreen.
  `DT_GAMESCOPE_ARGS` in `~/.dtprofile` adds options, for example
  `-F fsr -w 1280 -h 720` (draw at 720p, upscale to the monitor).
  From a terminal: `dtgamescope COMMAND`.
- Steam itself isn't wrapped. For a Steam game, put
  `gamescope -f -- %command%` in the game's *Launch Options* in Steam.

## Touchscreens and tablets

On a touchscreen Clanker adds what CDE's applications lack:

| Gesture | Does |
|---|---|
| Tap | Click |
| Drag with one finger | Drag (move windows, select text, drag files) |
| Long press (about half a second, finger still) | Right-click: opens context menus |
| Drag with two fingers | Scroll (up, down, left, right) |

The **on-screen keyboard** is the keyboard button below the lock in the
Front Panel. It uses an established keyboard application: onboard,
florence, xvkbd or matchbox-keyboard, whichever is installed (install
one with your package manager, e.g. `apt install onboard`).
`DT_KEYBOARD` in `~/.dtprofile` picks another. Settings >
Accessibility can show it at every login.

With a touchscreen, CDE's applications also get **larger controls**
(scroll bars, menus, buttons, list rows) that are easier to hit with a
finger; Settings > Accessibility turns them off or on.

Tuning, in `~/.dtprofile`: `DT_TOUCH_HOLD_MS` (long-press time, default
600), `DT_TOUCH_SCROLL_PX` (finger travel per scroll step, default 40).
`DT_NO_TOUCH=1` turns the gestures off; `DT_TOUCH=1` turns them on even
when no touchscreen was found at login (for one plugged in later).
Gestures need X.Org 1.13 or newer (XInput 2.2).

## Accessibility

Settings > Accessibility. Each line is a switch: select it and press
**Change** (or double-click it).

- **Sticky keys**: press Shift, Ctrl or Alt, then the other key, instead
  of holding both. Press a modifier twice to lock it.
- **Slow keys**: a key counts only when held for a moment (avoids
  accidental presses).
- **Bounce keys**: a key pressed again right away is ignored.
- **Mouse keys**: the numeric keypad moves the pointer (5 clicks).
- **Turn these on and off from the keyboard**: press Shift five times
  for sticky keys, or hold Shift for eight seconds for slow keys.
- **Large mouse pointer**: for applications started afterwards.
- **Show the on-screen keyboard at login**.
- **Larger controls for touch**: wider scroll bars, taller menu items,
  buttons and list rows, bigger check boxes, for applications started
  afterwards. On when a touchscreen is found at login, unless you turn
  it off here.

**On-Screen Keyboard** in the same window shows or hides the keyboard
right away.

For **high contrast**, choose the *HighContrast* (white text on black,
yellow active window) or *HighContrastLight* (black on white, navy active
window) palette in Settings > Color.  (*BlackWhite* and *WhiteBlack* are
only listed on monochrome displays.) For **larger text**, use Settings > Font.

These settings work on any X server (they are the keyboard's built-in
AccessX features) and are applied again at every login.

## Colors and themes

- Settings > Color sets the palette. CDE's applications, the Front
  Panel and the window frames use it.
- **Apply colors to GTK and Qt applications** (same window) makes
  LibreOffice, GTK and Qt applications use the palette too. It is on
  from a new user's first login; untick it to keep their own look
  (the choice is remembered). Homes that already used CDE keep what
  they had:
  - **Qt and KDE applications** (Konsole, Dolphin, Kate, Konqueror,
    VLC…): install **qt5ct and qt6ct** (`apt install qt5ct qt6ct`) and
    Qt 5 and Qt 6 applications both take the palette, with Motif-style
    etched separators in their menus. Your own qt5ct/qt6ct settings
    (made for another desktop, NsCDE for example) are kept aside while
    CDE sessions run and put back when you log out or untick the box.
    Without qt5ct/qt6ct, Qt applications get Qt's GTK platform theme,
    which takes only some of the colors. A `QT_QPA_PLATFORMTHEME` of
    your own in `~/.dtprofile` wins. KDE applications also get the
    palette, and Qt's Fusion style, from a `kdeglobals` CDE keeps in
    `~/.dt/theming/xdg` and reads before yours during CDE sessions only,
    so your Plasma colors or Kvantum style (Breeze Dark, say) no longer
    show through there; your own `~/.config/kdeglobals` is not changed.
    A "CDE" color scheme is also written for KDE, so Plasma's Colors
    settings can use the palette too if you want it there.
  - **GNOME (libadwaita) applications** (Calculator, Text Editor,
    Settings panels…) ignore GTK themes, so CDE puts the palette and
    Motif-style buttons in your GTK 4 style sheet
    (`~/.config/gtk-4.0/gtk.css`) during CDE sessions. Yours, if you
    have one, is set aside (a link stays a link) and comes back when
    you log out or untick the box. They keep their own title bars.
  - **Firefox, LibreWolf and Thunderbird** (also from Flatpak or
    Snap): their tab strip, menus, dialogs, scroll bars and form
    controls take the palette (a marked line in each profile's
    `user.js` turns off their libadwaita colors; it is set back when
    you untick the box). Firefox's address bar row keeps its own light
    or dark color. A Thunderbird or Firefox that is open takes it at
    its next start.
  - **Chrome, Chromium, Brave, Edge, Vivaldi and Opera** (also from
    Flatpak): at login each profile that uses the browser's default
    theme is switched to *GTK* (Settings > Appearance > Theme in the
    browser), so the window takes the palette. A profile with a theme
    from the Web Store is left alone, and a browser that is open is
    done at the next login. Unticking the box sets back what was
    there. Electron applications (VS Code, Discord…) follow GTK too.
  - **Text size**: GTK and Qt applications also take the size chosen
    in Settings > Font, in their own Sans and Monospace fonts (GTK's
    `settings.ini` and qt5ct/qt6ct's `[Fonts]`; your other GTK
    settings are kept, and your own files come back when you log out).
  - **Flatpak applications** are allowed to read the theme
    (`flatpak override --user`, read-only, done once).
  - **Other desktops are left as they were.** When you log out of
    CDE, Firefox, LibreWolf, Thunderbird and the Chromium browsers get their own
    colors back, your own qt5ct/qt6ct settings and GTK 4 style sheet return, and the session
    settings CDE shared with D-Bus and
    systemd (Qt theme, desktop name...) are set back to what they were
    before. A browser still open is switched back when it closes.
    Logging in to CDE again applies the CDE colors again. If a CDE
    session ends without logging out (a crash, a power cut), the next
    desktop you log in to does this at its start (an XDG autostart
    entry, `/etc/xdg/autostart/dtthemerestore.desktop`).
- **At login** CDE writes again any of these theme files that are
  missing or older than the installed CDE (after an upgrade), from the
  current palette, so they are right without opening Settings > Color.
- GTK applications **change color at once**, without restarting them
  or logging out, when `xsettingsd` is installed (`apt install
  xsettingsd`). Without it they pick up the new colors when restarted.
  A `GTK_THEME` set for all desktops (for example in
  `/etc/environment`) no longer hides the palette: CDE sessions empty
  it while `xsettingsd` runs.
- **CDE's icons everywhere**: Settings > Session > **Icons** switches GTK
  applications (and Qt ones that follow GTK, see above) and the
  application menu to CDE's own icons: folders, the home folder,
  terminal, editor, calculator, mail, trash, printer, help, and Motif
  versions of Firefox, Thunderbird, GIMP, VLC, LibreOffice and others.
  Icons CDE has no picture for come from your usual theme. The theme
  is made once in `~/.local/share/icons/CDE` (`dticontheme`); it needs
  `xsettingsd` for running applications to follow.
- Window frames under xfwm4 change at once (xfwm4 restarts in the
  background; your windows stay open).
- CDE's own applications (File Manager, Text Editor, Terminal, Help,
  Settings, the Front Panel, …) change color at once too. A few icons
  drawn in the old colors, and the workspace buttons' own colors, keep
  them until the application is restarted. `DT_NO_LIVE_PALETTE=1` turns
  this off.

### Flatpak, Snap and AppImage applications

While **Apply colors to GTK and Qt applications** (or Settings >
Session > Icons) is on, `dtsandboxtheme` lets sandboxed applications
see the CDE theme too, and takes it back when you log out of CDE or
untick the box:

- **Flatpak**: it adds to your global overrides (`flatpak override
  --user`) read-only access to `~/.themes` (GTK 2 and 3 applications),
  `~/.config/gtk-4.0` (GNOME/libadwaita applications) and the KDE color
  schemes and icons, plus `QT_QPA_PLATFORMTHEME=gtk3` so Qt and KDE
  applications follow the GTK theme (qt5ct and qt6ct are not in the
  Flatpak runtimes). Entries your own overrides already mention (also
  as `--nofilesystem`) are left alone and never removed; what CDE
  added is listed in `~/.dt/theming/flatpak-added`. To keep one
  application out, give it its own override, for example
  `flatpak override --user --nofilesystem=~/.themes org.example.App`.
  Qt 5 applications from older KDE runtimes take only some colors
  this way. While CDE has `~/.config/gtk-4.0` exposed, a Flatpak
  application cannot keep its own `gtk-4.0` settings.
- **Snap**: snaps have their own home, so a copy of the CDE GTK theme
  goes to `~/snap/NAME/current/.themes` (and the GTK 4 style sheet to
  `.config/gtk-4.0/gtk.css` there when the snap has none), for each
  snap you have run; a snap that has a CDE theme of its own keeps it.
  Untested so far.
- **AppImage** applications run with the session's own settings, so
  GTK and Electron ones (which use the system's GTK) take the palette
  like any other application. A Qt AppImage takes it only if it
  bundles Qt's GTK platform theme: start it with
  `QT_QPA_PLATFORMTHEME=gtk3` (qt5ct and qt6ct from the system do not
  load into a bundled Qt).
- GNOME applications' light or dark preference (the portal's color
  scheme) is not changed by CDE.

## The terminal

The Terminal button and every action that opens a terminal run
`dtterminal`, which picks **kitty**, then **Ghostty**, then KDE's
**Konsole**, then the classic **dtterm**, whichever is installed
(dtterm on machines with less than 768 MB of memory, where the others
are too heavy; choosing one in Settings still uses it). kitty and
Ghostty get the current CDE palette: a black background with white
text (bright colors to match), the
active-window color for the cursor, selection and current tab, flat
Motif-style tabs, and the window manager's Motif frame instead of
their own title bar. The colors follow the palette each time a
terminal opens (`~/.dt/terminal-theme/`); fonts, keys and other
settings in your own `kitty.conf` or Ghostty config stay as they are.
Konsole keeps your own profile and only takes a "CDE" color scheme
made from the palette.

- **Choose the terminal:** Settings > Session > *Terminal* (Change
  cycles through Automatic and the installed ones of kitty, Ghostty,
  Konsole and dtterm), or write the name to `~/.dt/terminal`.
- **Another background:** write `palette` (the palette's text-area
  color, as dtterm used to show it) or a color such as `#203040` to
  `~/.dt/terminal-background`, or set `DT_TERMINAL_BACKGROUND` in
  `~/.dtprofile`. dtterm follows it too.
- **Their own colors instead:** `DT_TERMINAL_THEME=no` in
  `~/.dtprofile`.
- **Copy and paste in dtterm:** select text and press **Ctrl+Shift+C**;
  **Ctrl+Shift+V** pastes (the same clipboard as other programs).
  Ctrl+C still interrupts the running program.
- **Scroll-back in dtterm:** 2000 lines (classic CDE kept only 96).
  Change it with `Dtterm*saveLines: 5000` in `~/.Xdefaults` or
  `dtterm -sl 5000` (`10s` means ten screens; at most 32767 lines).
- Old actions that use dtterm-only options (`-C`, `-xrm`, `-sb` …)
  still open dtterm. If kitty or Ghostty cannot start (no OpenGL, as
  on very old graphics), dtterm opens instead.
- Install: `apt install kitty` or `apt install konsole` (Ghostty
  comes from its own packages).

## Using Xfce or KDE applications

Settings > Session > **Applications** chooses which desktop's
applications the Text Editor, Terminal and Home Folder buttons (and
the same actions elsewhere) open. Change offers only the sets that
have something installed:

| CDE | Xfce | KDE |
|---|---|---|
| Text Editor (dtpad) | Mousepad | Kate (or KWrite) |
| Terminal (dtterm) | xfce4-terminal | Konsole |
| File Manager (dtfile) | Thunar | Dolphin |
| Mail (dtmail) | Thunderbird, Evolution, Geary, Claws Mail | KMail (or Thunderbird) |
| Calendar (dtcm) | Orage, GNOME Calendar, Evolution, Thunderbird | KOrganizer, Merkuro |
| Calculator (dtcalc) | Galculator, GNOME Calculator, MATE's, Qalculate | KCalc, Kalk |
| Print Manager (dtprintinfo) | system-config-printer | KDE's printer settings |

For mail, calendar and calculator the first one installed is used (the
"Xfce" column also covers the GNOME and MATE ones).

CDE's own Calculator has three modes: **Scientific**, **Financial**
(loans, interest, present and future value, depreciation) and
**Developer** (hexadecimal, octal and binary; And, Or, Xor, Not and bit
shifts). Switch with the Mode list above the keys, or right-click the
keys and choose the mode. `dtcalc -mode developer` starts in it.
In Scientific mode the `^` key (also a dead `^` key) is y^x, so
`2^10=` gives 1024; in Developer mode `^` is Xor.
Two more modes open in a window of their own, from the same Mode list
or right-click menu:

- **Units**: convert length, mass, volume, area, speed, temperature,
  data (kB/MB/GB and KiB/MiB/GiB) and time. Pick a category, type a
  value and choose the From and To units; **Swap** reverses them.
- **Everyday**: percent of a number, percent change, a discount, a tip
  split between people, and adding or removing tax.

**Options > History...** (also in the right-click menu) lists the last
50 results of the session, newest first, as `12 + 30 = 42`. Select one
and press **Copy** to put the result on the clipboard, or **Use** (or
double-click it) to put it back in the display. The history is not
saved when the Calculator closes.

The Xfce applications use your CDE palette and follow palette changes
live; Konsole gets the CDE color scheme. When the chosen application is
not installed, CDE's own opens instead, so nothing breaks. Install them
with e.g. `apt install thunar mousepad xfce4-terminal xsettingsd` or
`apt install dolphin kate konsole`.

### KDE applications in a CDE session

When KDE Frameworks are installed, the CDE session presents itself to
KDE programs the way a Plasma session does (`KDE_FULL_SESSION`), while
the menu and autostart still follow CDE's own entries:

- Konsole, Dolphin, Kate and the rest use your KDE settings, KDE file
  dialogs, and "Open with" lists the installed applications.
- When you log in through CDE's own login screen, KWallet and GNOME
  Keyring are unlocked with your password.
- Files open with KDE's opener (`xdg-open` uses `kde-open`).

`DT_NO_KDE=1` in `~/.dtprofile` turns this off.

### MaXX Desktop applications

When the MaXX Interactive Desktop is installed (in `/opt/MaXX`), its
programs show up in CDE's application menu and in the Front Panel's
Install Icon, with their own icons. The Recommended list offers them
for the matching button too:

| Program | Kind |
|---|---|
| Winterm | terminal |
| XNEdit | text editor |
| ROX-Filer | file manager |
| Image Viewer (MaXX) | picture viewer |
| SceneViewer | Open Inventor 3D viewer |
| IconSmith | icon editor |
| Gr_osview, Gmemusage, Xsensors | system monitors |

They run through `dtmaxx`, which gives each one the environment MaXX's
own session would: its `bin` folder and bundled libraries. That
environment is set for that program alone, so the rest of the session
keeps the system's libraries. Any other MaXX program runs the same way
from a terminal: `dtmaxx PROGRAM [arguments]`, for example
`dtmaxx toolchest`.

MaXX's programs read their fonts and colors from `~/.maxxdesktop`. If
that folder is missing, it is copied from MaXX's template the first
time. CDE does not run MaXX's own first-login script, since that one
also moves your `.Xdefaults`, `.xinitrc` and other files aside.

## Printing

The Print Manager (the printer on the Front Panel) and the desktop's
**Print** action use CUPS:

- **Network printers that need no driver** (IPP Everywhere, AirPrint,
  Mopria; most printers sold since about 2015) appear on their own,
  next to the printers you set up. CUPS 2.2 or later finds them on the
  network, and the first job sent to one sets it up.
- **Default printer**: `LPDEST`, then `PRINTER`, then the CUPS default
  (`lpoptions -d NAME` sets yours).
- **Start/Stop** in the Print Manager use `cupsaccept`, `cupsreject`,
  `cupsenable` and `cupsdisable`, or the old `accept`/`enable` names on
  older systems. CUPS may ask for an administrator password or require
  the `lpadmin` group.
- **Add Printer...** in the Print Manager's *Printers* menu opens
  `system-config-printer` if it is installed, otherwise the CUPS web
  page (`http://localhost:631/admin`) in your browser; if neither is
  available it explains how to add a printer.

On systems without CUPS 2.2 only printers you set up are listed.

## Laptops

- **Touchpad**: Settings > Mouse > *Touchpad*: tap to click, natural
  scrolling, two-finger scrolling, disable while typing, speed. Applied
  again when a touchpad is plugged in.
- **Keys**: brightness, volume, mute and microphone keys work.
- **Lid and sleep**: the screen locks before the computer suspends.
- **Suspend, Restart, Shut Down** (Workspace menu) use systemd-logind
  or elogind, else ConsoleKit2, else the system's own `shutdown`,
  `reboot`, `zzz` (BSDs, Void), `acpiconf` (FreeBSD) or
  `/sys/power/state`; those last ones usually need root or a group
  membership, and a dialog says so when nothing was allowed.
- **Monitors**: plugged-in and removed monitors and resolution changes
  are handled; windows stay on screen.

## Session options (~/.dtprofile)

Settings > Session writes these for you. You can also set them in
`~/.dtprofile` by hand (`NAME=value; export NAME`). They are read at
login.

| Variable | Effect |
|---|---|
| `DT_WINDOW_MANAGER=dtwm` / `xfwm4` / `kwin_x11` / `i3` | Choose the window manager (default: xfwm4 when installed) |
| `DT_NO_DBUS=1` | Don't start a D-Bus session bus |
| `DT_NO_XDG_AUTOSTART=1` | Don't run autostart applications (`~/.config/autostart`, `/etc/xdg/autostart`; started with `dex`, systemd's autostart target, or by the session itself when neither is there) |
| `DT_NO_TOUCHPAD=1` | Don't apply the touchpad settings |
| `DT_NO_LOCK_ON_SLEEP=1` | Don't lock before suspend |
| `DT_NO_COMPOSITOR=1` | Never start the compositor |
| `DT_NO_SYSTEMD_SESSION=1` | Don't start systemd's graphical session |
| `DT_ALTWM_NO_PANEL=1` | No Front Panel under other window managers |
| `DT_NO_TOUCH=1` / `DT_TOUCH=1` | Touchscreen gestures off / always on |
| `DT_TOUCH_HOLD_MS`, `DT_TOUCH_SCROLL_PX` | Tune the gestures |
| `DT_NO_SYSTRAY=1` | No system tray in the Front Panel |
| `DT_KEYBOARD=command` | The on-screen keyboard to use |
| `DT_TASKMANAGER=command` | The task manager to use |
| `DT_XFWM_GTK_THEME=name` | GTK theme for xfwm4's window menu (default CDE-wm) |
| `DT_NO_DISPLAYS=1` | Don't turn on or arrange monitors when they are plugged in |
| `DT_GAMESCOPE_ARGS=...` | More gamescope options for games started in Gamescope |
| `DT_NOTIFY=command` / `DT_NO_NOTIFY=1` | The notification program to use / none |
| `DT_NO_CLIPBOARD=1` | No clipboard manager at login |
| `DTSOURCEPROFILE=true` | Also read `~/.profile` at login |
| `TT_ALLOW_REMOTE=1`, `DT_ICE_TCP=1` | Allow ToolTalk / the session manager over the network (off by default) |

The ToolTalk database server, `rpc.ttdbserverd`, accepts plain (`AUTH_UNIX`) requests only from this machine. If several machines share ToolTalk databases over NFS, start it with `-r` on the file server to allow them again. `-a des` is the secure choice where DES authentication is available.

## Files Clanker keeps in your home folder

| File | Written by |
|---|---|
| `~/.dtprofile` | Settings > Session (a marked block at the end; the rest is yours) |
| `~/.dt/types/clanker-panel.fp`, `.dt` | Settings > Front Panel |
| `~/.dt/types/clanker-modern.dt`, `~/.dt/modern-apps` | Settings > Session > Applications (Xfce or KDE) |
| `~/.dt/gamescope` | Settings > Session > Games: in Gamescope |
| `~/.dt/displays/` | Monitor arrangements, one file per set of connected monitors |
| `~/.dt/accessibility` | Settings > Accessibility |
| `~/.dt/touchpad` | Settings > Mouse > Touchpad |
| `~/.dt/theming/env`, `~/.themes/CDE` | Settings > Color (GTK and Qt themes) |
| `~/.dt/theming/flatpak-added`, `snap-added` | What `dtsandboxtheme` gave Flatpak and Snap applications (taken back at logout) |
| `~/.local/share/themes/CDE`, `CDE-wm` | Window frames and window menu under xfwm4 |
| `~/.dt/errorlog` | Messages from the desktop's programs |

Deleting one of these returns that part of the desktop to its defaults
(at the next login for `~/.dtprofile`).

## Troubleshooting

- **Something doesn't start or look right**: read `~/.dt/errorlog`.
- **"The desktop messaging service (ToolTalk) is not running"**: the
  programs can't talk to each other (the Text Editor then runs on its
  own and the Calendar keeps working; the Icon Editor and File Manager
  quit). `~/.dt/errorlog` has the full ToolTalk error and, from the Session Manager, the likely cause:
  usually `rpcbind` is not running or `ttsession` is not installed.
- **The Front Panel is broken after changes**: delete
  `~/.dt/types/clanker-panel.fp` and `.dt`, then log in again (or use
  Workspace menu > Restart Workspace Manager).
- **The login screen changed after installing another desktop**:
  some desktops' packages bring their own login screen (installing
  LXDE on Debian brings LightDM, through light-locker) and make it the
  default. To get CDE's back: `sudo systemctl disable lightdm` (or
  that desktop's), `sudo systemctl enable dtlogin`, then restart.
- **A setting doesn't take effect**: Session options and the window
  manager are read at login; log out and in again.
- **A browser or Electron app (Claude, VS Code...) asks you to sign
  in again after using another desktop**: they keep logins in the
  password manager of the desktop they run in. In Settings > Session,
  double-click **Saved logins of browsers and Electron programs** to
  choose CDE's: *KWallet* (as Plasma), *GNOME Keyring* (as GNOME, Xfce,
  Cinnamon), or *Automatic* (KWallet when KDE's is installed); log out
  and in again. Desktops without one (TDE,
  a window manager on its own) need the program started with
  `--password-store=kwallet6` (or `gnome-libsecret`): copy its entry
  from `/usr/share/applications` to `~/.local/share/applications` and
  add the option after the program on its `Exec=` lines.
- **"The desktop messaging system could not be started" at login**:
  ToolTalk (`ttsession`) could not start. The message now says what
  it found wrong, also written to `~/.dt/errorlog`: rpcbind not
  installed or not running (install the `rpcbind` package; as root
  `systemctl enable --now rpcbind`, `rc-update add rpcbind` with
  OpenRC, `ln -s /etc/sv/rpcbind /var/service/` with runit,
  `sysrc rpcbind_enable=YES` on FreeBSD, `rcctl enable portmap` on
  OpenBSD, otherwise `service rpcbind start`), the
  loopback network down, this computer's name missing from
  `/etc/hosts` (add a line like `127.0.1.1  yourhostname`),
  `ttsession` not in `PATH`, or the home folder not writable.
- **Calendar says "rpc.cmsd is not responding"**: the calendar server
  isn't running. Systems without inetd (most current Linux) start it
  with systemd; once, as root:
  `systemctl enable --now /usr/dt/config/systemd/dtcmsd.service`.
  It only answers this computer, whether started by systemd or inetd;
  add `-n` to its `ExecStart` (or inetd.conf) line to share calendars
  over the network.
- **Two Wi-Fi icons, one floating; "an authentication agent already
  exists"**: older versions saved tray applets and agents in the
  session and started them a second time at login. Now programs that
  start at login anyway (autostart entries, the window manager) are
  neither saved nor restored, so this clears up by itself at the next
  login.
- **Return to plain CDE**: put `DT_WINDOW_MANAGER=dtwm` and the
  `DT_NO_...` variables you want in `~/.dtprofile`.
