# Customizing CDE

Most of CDE is set up with plain text files. Settings changes most
things through windows; this page is for the rest: your own actions and
file types, Front Panel controls, window manager menus and keys,
resources, and what runs when you log in.

## Where the files are

CDE looks in three places, and the first one that has a file wins:

| Place | For | Notes |
|---|---|---|
| `~/.dt` | You | Your own actions, Front Panel, menus, sessions |
| `/etc/dt` | The whole system | Changes made by the administrator; copy a file from `/usr/dt` here before changing it |
| `/usr/dt` | Installed by CDE | Replaced by every install: don't edit |

Inside each, `appconfig/types/<language>` holds actions, data types and
Front Panel files, `appconfig/icons/<language>` icons,
`appconfig/help/<language>` help volumes and `config` (or `config/<language>`)
the window manager, session and login files. `<language>` is `C` for
English.

`dtsearchpath -v` prints the exact search paths of your session. They
can be extended with environment variables in `~/.dtprofile`, for
example `DTSPUSERAPPHOSTS`, `DTSPUSERDATABASEHOSTS`, `DTSPUSERICON` and
`DTSPUSERHELP` (and their `DTSPSYS...` versions in `/etc/dt`).

## Actions and data types

Actions and data types are defined in `.dt` files: yours go in
`~/.dt/types/`. The easiest way to make one is **Create Action**
(`dtcreate`, in Application Manager > Desktop_Apps).

An action that opens a file in a program:

```
ACTION EditWithGeany
{
    LABEL         Edit with Geany
    TYPE          COMMAND
    EXEC_STRING   geany "%Arg_1%"
    ICON          Dtpenpd
    WINDOW_TYPE   NO_STDIO
    DESCRIPTION   Opens the file in Geany.
}
```

A data type, here for Markdown files, made of attributes (what it looks
like and which actions it has) and criteria (how CDE recognises it):

```
DATA_ATTRIBUTES MARKDOWN
{
    ACTIONS       Open,EditWithGeany,Print
    ICON          Dtdata
    IS_TEXT       true
    MIME_TYPE     text/markdown
    DESCRIPTION   A Markdown document.
}

DATA_CRITERIA MARKDOWN1
{
    DATA_ATTRIBUTES_NAME  MARKDOWN
    MODE                  f
    NAME_PATTERN          *.md
}

ACTION Open
{
    ARG_TYPE      MARKDOWN
    TYPE          MAP
    MAP_ACTION    Dtpad
}
```

`MODE f` means "a plain file" (`d` a folder, `x` executable, `!` not).
`EXEC_STRING` can also ask for a file when started without one:
`%Arg_1"File to open:"%`.

After changing `.dt` files, run **Reload Actions** (Application Manager >
Desktop_Tools) or `dtaction ReloadActions`. The examples in
`/usr/dt/appconfig/types/C/*.dt` (for instance `dtpad.dt`) show every
keyword in use; `man dtactionfile` and `man dtdtfile` describe them.

## Front Panel

The Front Panel is built from `.fp` files in the same `types`
directories. The default one is `/usr/dt/appconfig/types/C/dtwm.fp`.
Controls you drag onto the panel or into its subpanels are saved by CDE
in `~/.dt/types/fp_dynamic/`.

To change a control, put a file such as `~/.dt/types/my.fp` with a
control of the same name:

```
CONTROL Home
{
  TYPE              icon
  CONTAINER_NAME    Top
  CONTAINER_TYPE    BOX
  POSITION_HINTS    3
  ICON              Fphome
  LABEL             Home Folder
  PUSH_ACTION       DtfileHome
  DROP_ACTION       Dtfile
}
```

`DELETE True` in a control removes it, and `LOCKED True` (in
`/etc/dt`) stops users from changing it. Then **Restart Workspace
Manager** from the Workspace menu (right-click the desktop background:
opened over a window, as with Alt+F10, that entry is greyed out).

## Window manager: menus, keys and mouse

dtwm reads the first of these that exists:

1. `~/.dt/<language>/dtwmrc`
2. `~/.dt/dtwmrc`
3. `/etc/dt/config/<language>/sys.dtwmrc`, then `/etc/dt/config/sys.dtwmrc`
4. `/usr/dt/config/<language>/sys.dtwmrc`, then `/usr/dt/config/sys.dtwmrc`

Copy the system file to `~/.dt/dtwmrc` and change it, then **Restart
Workspace Manager**. For just your own keyboard shortcuts you don't need
this: **Settings > Shortcuts** writes `~/.dt/shortcuts.dtwmrc`, which the
standard file includes.

### Default keys

| Keys | Does |
|---|---|
| Alt+Tab, Alt+Shift+Tab | Switch windows (`dtswitch`) |
| Alt+Escape, Alt+Shift+Escape | Next/previous window without the switcher |
| Alt+Up, Alt+Down | Shuffle windows up/down |
| Alt+Space, Shift+Escape | Window menu |
| Alt+F4 | Close the window |
| Alt+F10 | Workspace menu (this binding wins over the window menu's Alt+F10 for Maximize) |
| Alt+F5, F7, F8, F9 | Restore, move, resize, minimize (shown in the window menu) |
| Alt+F6 | Next window of the same application |
| Windows key (alone), Alt+F2 | Application menu |
| Windows+Left/Right | Tile to the left/right half |
| Windows+Up / Windows+Down | Maximize / restore |
| Windows+E, T, A, I, S, R | Home folder, terminal, Application Manager, Settings, Search, Run |
| Windows+L | Lock the screen |
| Windows+P | Next display layout |
| Windows+V | Clipboard history |
| Print, Alt+Print | Screenshot of the screen / window |
| Brightness, volume and mute keys | Work when the keyboard has them |
| Alt+Ctrl+Shift+! | Switch between your window manager settings and the built-in defaults (and back) |

### Default mouse

| Mouse | Where | Does |
|---|---|---|
| Right button | Desktop | Workspace menu |
| Left drag | Desktop | Select icons |
| Right button | Window frame or icon | Window menu |
| Double-click | Title bar | Maximize/restore |
| Alt + left drag | Window | Move it |
| Alt + right button | Window | Minimize it |

### Syntax

```
Menu DtRootMenu
{
    "Workspace Menu"      f.title
    "Terminal"            f.exec "dtterm"
    "Text Editor"         f.action Dtpad
     no-label             f.separator
    "Restart Workspace Manager..."  f.restart
}

Keys DtKeyBindings
{
    Mod4<Key>g    root|icon|window    f.exec "gimp"
}
```

`Mod4` is the Windows (Super) key. `man dtwmrc` lists every `f.`
function; the useful ones include `f.exec`, `f.action`, `f.menu`,
`f.maximize`, `f.minimize`, `f.kill`, `f.next_workspace`,
`f.goto_workspace`, `f.tile_left` and `f.tile_right`.

Resources set dtwm's behavior, for example in `~/.Xdefaults`:

```
Dtwm*keyboardFocusPolicy:  pointer
Dtwm*focusAutoRaise:       true
Dtwm*0*workspaceCount:     6
```

## Resources (application settings)

Motif programs read X resources. Put yours in `~/.Xdefaults`; the
session loads it at login, and `xrdb -merge ~/.Xdefaults` applies it at
once (programs started afterwards use it). For example:

```
Dtterm*saveLines:          5000
Dtterm*scrollBar:          true
Dtpad*wrapToFit:           true
Dtcalc*mode:               financial
```

The defaults of each program are in `/usr/dt/app-defaults/<language>/`
(`Dtterm`, `Dtpad`, `Dtfile`...), and the session's own in
`/usr/dt/config/<language>/sys.resources`.

## Sessions and login scripts

dtsession saves your windows when you log out (the **current** session)
and can also keep a **home** session to come back to (Settings >
Session).

| File | When it runs or is read |
|---|---|
| `~/.dtprofile` | At login, before the desktop starts: environment variables and session options (see the [User Guide](https://github.com/astartes-gaming/clanker-desktop-environment/blob/master/docs/USER-GUIDE.md#session-options-dtprofile)). Output must not need a terminal. |
| `~/.dt/sessions/sessionetc` | Each login, after the session has started: start your own programs here. It is run directly, so make it executable and start it with `#!/bin/sh`. |
| `~/.dt/sessions/sessionexit` | When you log out (executable, like `sessionetc`). |
| `~/.dt/sessions/current/`, `~/.dt/sessions/home/` | The saved sessions: `dt.session` (the programs), `dt.resources`, `dt.settings`. Delete `current` to start with a clean desktop. |
| `/usr/dt/config/Xsession.d/`, then `/etc/dt/config/Xsession.d/` | System-wide scripts sourced (in name order) by every CDE login; executable files only. |

## Login screen (dtlogin)

dtlogin's files are in `/usr/dt/config`; copy one to `/etc/dt/config`
before changing it, and restart dtlogin
(`sudo systemctl restart dtlogin`).

| File | Sets |
|---|---|
| `Xconfig` | dtlogin's own options and which other files it uses |
| `Xservers` | Which X servers to start |
| `Xresources` (`<language>/Xresources`) | The look and the text of the login screen |
| `Xsetup`, `Xstartup`, `Xreset` | Scripts run before the login screen, at login, and at logout (as root) |
| `Xaccess` | Which remote hosts may use XDMCP |
| `Xsession` (in `/usr/dt/bin`) | Starts the CDE session |

Using another login screen instead (SDDM, GDM, LightDM...) is in
[[Installing on your distribution]] and the results of each in
[[Compatibility]].

## Installing an application into CDE

An application that comes with CDE files (actions, icons, help) under
its own directory, laid out as `<app>/dt/appconfig/...`, is made visible
to every user with:

```sh
sudo dtappintegrate -s /opt/myapp        # -u removes it again
```

It links those files into `/etc/dt/appconfig` and gathers the
Application Manager again. Each user can also put the files in `~/.dt`.

## Scripting with dtksh

`dtksh` is ksh93 with commands for Xt, Motif and CDE, so a script can
open real CDE windows and dialogs:

```sh
#!/usr/dt/bin/dtksh
XtInitialize TOP hello Hello "$@"
XtCreateManagedWidget BTN btn XmPushButton $TOP \
    labelString:"Hello from dtksh - click to close"
XtAddCallback $BTN activateCallback exit
XtRealizeWidget $TOP
XtMainLoop
```

More examples are in the source tree (`cde/programs/dtksh/examples`),
and `man dtksh` lists the commands.
