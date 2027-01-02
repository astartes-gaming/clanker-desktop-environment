---
name: run-clanker-desktop-environment
description: Build, run, and drive CLDE (the Clanker Desktop Environment, a CDE fork: dtwm, dtterm, dtpad, dtfile, dtstyle...). Use when asked to build CLDE/CDE, start or launch its programs, smoke-test a change, take a screenshot of a CDE window, click or type into one, measure memory, or run it on an emulated old CPU.
---

CLDE is Motif/X11 desktop software built with autotools in `cde/`. Agents
drive it with `.claude/skills/run-clanker-desktop-environment/driver.sh`,
which runs programs on a private, headless Xvfb display with a throwaway
home, then clicks, types and takes screenshots with xdotool and xwd.
All paths are relative to the repository root.

## Prerequisites

Debian/Ubuntu (this list is CI's build list plus the driver's tools;
resolved with `apt-get -s` on Debian 13):

```bash
sudo apt-get install -y autoconf automake bison build-essential file flex g++ git ksh libcrypt-dev libdbus-1-dev libfreetype6-dev libjpeg-dev liblmdb-dev libmotif-dev libpam0g-dev libssl-dev libtirpc-dev libtool libutempter-dev libx11-dev libxaw7-dev libxft-dev libxinerama-dev libxmu-dev libxpm-dev libxrender-dev libxss-dev libxt-dev locales m4 ncompress opensp patch python3 rpcbind tcl-dev x11-xserver-utils x11proto-fonts-dev xbitmaps xfonts-100dpi xfonts-75dpi rpcsvc-proto xvfb xdotool x11-apps x11-utils imagemagick dbus qemu-user
```

## Build

```bash
sh .claude/skills/run-clanker-desktop-environment/driver.sh build
```

This runs `./autogen.sh` and `./configure` the first time, then
`make -j$(nproc)` in `cde/`. A clean build takes several minutes; an
incremental one takes seconds. Nothing is installed: the driver runs the
binaries from the tree with `LD_LIBRARY_PATH` pointing at `cde/lib/*/.libs`.

## Run (agent path)

Quick check of the main programs (dtwm plus 8 apps), which exits non-zero
if any program fails to open a window or dies:

```bash
sh .claude/skills/run-clanker-desktop-environment/driver.sh smoke
sh .claude/skills/run-clanker-desktop-environment/driver.sh stop
```

It prints one line per program (`window yes running yes PSS ... RSS ...`)
and saves `/tmp/clde-run-$(id -u)/smoke.png`. Look at that image.

Step by step: start the calculator, click it so it gets focus, type, and
take a screenshot (the display shows `36.00`):

```bash
D=.claude/skills/run-clanker-desktop-environment/driver.sh
sh $D start                  # Xvfb :57, private session bus, throwaway home
sh $D wm                     # dtwm (and its front panel); prints the pid
sh $D run dtcalc             # prints the pid; log in /tmp/clde-run-UID/logs/
sh $D wait Dtcalc            # waits for the window by WM_CLASS; prints its id
sh $D windows                # id class "title" WxH+X,Y for each window
sh $D click 250 90
sh $D type '12*3='
sh $D ss /tmp/clde-run-1000/calc.png
sh $D stop
```

Other commands: `key Return` (xdotool key names), `mem PID` (PSS and RSS
in kB), `ss FILE PERCENT` (scaled). Run `sh $D` alone for the list.

Variants (both are environment variables of the driver):

```bash
CLDE_BIN=/usr/dt/bin sh $D run dtpad -standAlone                # the installed build
CLDE_RUNNER="qemu-x86_64 -cpu Opteron_G1-v1" sh $D run dtterm   # an emulated 2003 CPU
```

For library-only changes, check that nothing is left unresolved:

```bash
LD_LIBRARY_PATH=$(find cde/lib -type d -name .libs | tr '\n' ':') ldd -r cde/programs/dtpad/.libs/dtpad | grep -c 'undefined symbol'
```

That prints `0` when everything resolves.

## Run (human path)

`sudo make install` in `cde/` installs to `/usr/dt`, and dtlogin or
`/usr/dt/bin/Xsession` starts a full session. That needs root and a real
display; the driver needs neither. Full sessions (dtsession, screen lock,
logout) are tested in a VM (below), not with this driver.

## Run in a throwaway VM (no root on the host)

`vm.sh` makes Debian 13 QEMU VMs as the normal user: it downloads the
official `debian-13-genericcloud-amd64.qcow2` once (checked against
Debian's `SHA512SUMS`) into `~/.cache/clde-vm/base/`, gives each VM a small
qcow2 overlay, and a cloud-init seed with its own SSH key
(`~/.cache/clde-vm/ssh/`), a user `clde` with passwordless sudo inside the
VM, a 1 GiB swap file, and the X tools the driver needs. Use it for
`/usr/dt`, dtlogin, setuid programs, another Motif, or anything else that
needs root. Defaults are 512 MiB RAM and 2 vCPUs.

Don't compile in the VM. Build on the host, install into a DESTDIR, and
let `vm.sh install` copy that tree in:

```bash
V=.claude/skills/run-clanker-desktop-environment/vm.sh
make -C cde -j2 && make -C cde install DESTDIR=$HOME/.cache/clde-dest
sh $V create t1                          # seconds (first time: ~340 MB download)
sh $V start t1                           # first boot installs packages: ~2 min with KVM
sh $V install t1 $HOME/.cache/clde-dest  # or a tarball of that directory
sh $V ssh t1 'CLDE_BIN=/usr/dt/bin CLDE_DISPLAY=:1 sh driver.sh smoke'
sh $V get t1 /tmp/clde-run-1000/smoke.png ./smoke.png
sh $V stop t1; sh $V destroy t1
```

`install` unpacks the tree over the guest's `/` as root (files owned by
root, modes masked by umask 022), installs the Debian packages its ELF
files link against (found with the host's `readelf` and `dpkg -S`, so
this needs a Debian 13 host), adds `/usr/dt/lib` to the guest's
`ld.so.conf.d`, reports anything `ldd` still can't resolve, and copies
`driver.sh` to `~/driver.sh` in the guest. A non-root DESTDIR install
can't set setuid bits; where a test needs them:
`sh $V ssh t1 sudo chmod 4755 /usr/dt/bin/dtsession`.

More swap for a running VM: `sh $V swap t1 2048` (MiB). At create time:
`CLDE_VM_SWAP=0` for none, `CLDE_VM_PACKAGES=build` to also get the
compilers and `-dev` packages for a test that must build in the guest
(give it more RAM then: `CLDE_VM_MEM`).

`start` refuses to boot a second VM while any `qemu-system` process of
yours runs (`CLDE_VM_ALLOW_MANY=1`), or when the host has less free memory
than the VM plus 1 GiB (`CLDE_VM_FORCE=1`). KVM is used when `/dev/kvm` is
writable (it often is only while the user has a local seat), otherwise
TCG, which works but is much slower. Only the guest's SSH port is
forwarded, to 127.0.0.1. `CLDE_VM_CPU=Conroe` and similar emulate an old
CPU. `stop` signals only the PID in the VM's own pidfile; `vm.sh` never
touches libvirt or VMs it did not create.

## Test

There is no unit-test suite (no `TESTS` or `check_PROGRAMS`). The checks
are `driver.sh smoke` and CI's per-OS package builds in `.github/workflows/`.

## Gotchas

- The driver defaults to `LANG=C`; set `CLDE_LANG=C.UTF-8` to test a
  UTF-8 locale. With dtterm's default 8-bit font, characters outside
  Latin-1 show as `?` there.
- Motif programs set no `_NET_WM_PID`, so find windows by WM_CLASS
  (`Dtterm`, `Dtpad`, `Dtfile`, `Dtcalc`, `Dtstyle`, `Dticon`, `Dtcm`,
  `Dthelpview`), not by pid.
- dtwm uses click-to-focus: `click` inside a window before `type` or `key`.
- dtwm only starts if no other window manager owns the display. A dtwm
  left over from an earlier run makes the new one wait and exit. `stop`
  ends everything started with the throwaway home.
- The ToolTalk "not authorized" warning, and dtcm's "rpc.cmsd is not
  responding", are expected: there is no ToolTalk session or calendar
  daemon on the private display. The windows still work.
- libtool leaves wrapper scripts at `cde/programs/X/X`; the real binary is
  `cde/programs/X/.libs/X` (the driver picks it). Some programs sit one
  level deeper: `dtcm/dtcm`, `dthelp/dthelpview`.
- When a source file is removed from a library's `Makefile.am`, `make`
  does not relink the library. Delete its `.la` (for example
  `rm cde/lib/DtSvc/libDtSvc.la`) and rebuild.
- `qemu-x86_64 -cpu` emulates an old CPU's instructions, not its speed:
  it finds illegal instructions, not slowness.
- The driver's PATH is a copy of the system's without `pkexec`, `sudo`,
  `su`, `systemctl`, `loginctl`, `busctl`, `reboot`, `poweroff`, `halt`,
  `shutdown` and `xdg-open`, so a test program cannot change the machine
  or open things on your real desktop.

## Troubleshooting

- `driver: no built X under cde/programs` means the tree isn't built.
  Run `driver.sh build`.
- `driver: dtwm exited`: read `/tmp/clde-run-$(id -u)/logs/dtwm.log`. It
  is usually another window manager on `:57`; run `driver.sh stop` first.
- A smoke line shows `window no`: read that program's log in the same
  folder.
