# CDE applications

Clanker ships every program of the Common Desktop Environment. They all
use Motif, follow the palette chosen in **Settings > Color**, and live in
`/usr/dt/bin` (on the `PATH` of a CDE session). Each one has a manual
page (`man dtpad`) and help in the Help Viewer (**F1** or the **Help**
menu).

![Grace, NEdit, Calendar, Calculator and other classic programs](../images/classic-apps.png)

## Everyday programs

| Program | Command | What it does |
|---|---|---|
| File Manager | `dtfile` | Folders as icon views or trees. Double-click opens a file with the action for its data type; drag files onto Front Panel controls, other folders or the Trash. **Windows+E** opens your home folder. |
| Text Editor | `dtpad` | Plain-text editor with find/change, spell check, word wrap and printing. `dtpad -server` keeps one process for all windows. |
| Terminal | `dtterm` | VT220/xterm-compatible terminal. **Windows+T** opens Clanker's `dtterminal` instead: kitty, Ghostty or Konsole in the CDE colors when one is installed, else dtterm (Settings > Terminal chooses). |
| Calendar | `dtcm` | Appointments and to-do lists, other people's calendars, reminders. The calendar server `rpc.cmsd` keeps the data and needs `rpcbind`. `dtcm_insert`, `dtcm_lookup` and `dtcm_delete` do the same from a shell. |
| Mailer | `dtmail` | IMAP/POP/local mailboxes, attachments by drag and drop, vacation messages. `dtmailpr` prints a message. |
| Calculator | `dtcalc` | Scientific, financial and logical (hex, octal, binary) modes. |
| Icon Editor | `dticon` | Draws the `.pm` (color) and `.bm` (bitmap) icons CDE uses, in the sizes `.l`, `.m`, `.s` and `.t`. |
| Help Viewer | `dthelpview` | Reads CDE help volumes; `dthelpview -helpVolume FPanel` opens one directly. `dthelpprint` prints a volume. |
| Print Manager | `dtprintinfo` | Printers and their queues; drop a file on a printer to print it. |
| Screen saver | `dtscreen` | The screen savers and the lock screen (Settings > Screen). |
| Style Manager / Settings | `dtstyle` | Colors, fonts, backdrops, keyboard, mouse, sound, screen, windows and session. Clanker adds panels for displays, touch, accessibility, shortcuts and more; see the [User Guide](https://github.com/astartes-gaming/clanker-desktop-environment/blob/master/docs/USER-GUIDE.md#settings). |
| Application Manager | `dtaction Dtappmgr` | Every registered application, grouped in folders (Desktop_Apps, Desktop_Tools, Information, Office, Internet, Graphics, Games...). **Windows+A**. Every installed Linux application, Flatpaks and Snaps included, is in the application menu (the Windows key). |

## Programs for developers and administrators

| Program | Command | What it does |
|---|---|---|
| Create Action | `dtcreate` | Makes an action (and optionally a data type) for a program with a form; the result is a `.dt` file in `~/.dt/types` and an icon in your home folder. |
| App Builder | `dtbuilder` | Draws Motif user interfaces and generates C code (`dtcodegen`). |
| Desktop KornShell | `dtksh` | ksh93 with built-in commands for Xt, Motif and the CDE libraries, for writing graphical scripts. Examples are in the source tree, `cde/programs/dtksh/examples`. |
| Info Manager | `dtinfo` | Browser for large documentation libraries (InfoLib). |
| Action runner | `dtaction` | Runs an action by name: `dtaction Dtpad /etc/hosts`. |
| Application integration | `dtappintegrate` | Links an application's CDE files (actions, icons, help) into the system search paths. See [[Customizing CDE]]. |
| Search paths | `dtsearchpath`, `dtappgather` | Print the search paths the session uses; gather the Application Manager folders. |
| Input methods | `dtimsstart` | Chooses and starts an input method (for example for Japanese). |

## Commands Clanker adds

These are used by the Front Panel, the Workspace menu and the keyboard
shortcuts, and can be run from a terminal too.

| Command | What it does |
|---|---|
| `dtappfind` | The application menu (the Windows key alone, **Alt+F2**, **Windows+R**). `dtappfind -search` is the Search window (**Windows+S**): applications, settings and files. |
| `dtswitch` | The Alt+Tab window switcher. |
| `dtpower lock\|suspend\|reboot\|poweroff` | Lock, suspend, restart and shut down (Workspace menu). |
| `dtscreenshot [-window]` | Screenshot of the screen or the focused window (**Print**, **Alt+Print**). |
| `dtdisplays next` | Switches between display layouts (**Windows+P**). |
| `dtclipboard show` | Clipboard history (**Windows+V**). |
| `dtwatch start` / `dtwatch check` | Warns when a disk is almost full or the battery is low (started at login). |
| `dthwkeys` | Brightness and volume keys. |
| `dttouchpad`, `dtaccess`, `dticontheme` | Touchpad settings, accessibility settings, CDE's icons as a freedesktop icon theme. |
| `dtfplist` | Prints the Front Panel's controls. |

## Opening files: actions and data types

CDE decides what a file is (its **data type**) from its name, its
permissions or its contents, and each data type lists the **actions**
that can open it. Double-clicking a file in the File Manager runs the
first action, usually **Open**; the **Selected** menu lists the others.
Dropping a file on a Front Panel control or an application icon runs
that control's drop action with the file.

How to add your own is in [[Customizing CDE]].
