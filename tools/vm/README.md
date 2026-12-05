# Test VM

A small Debian 13 VM for testing Clanker/CDE end to end, built and run
**without root** (QEMU + KVM, user-mode networking).

```sh
# build CDE first (cd cde && ./autogen.sh && ./configure && make), then:
tools/vm/build-vm.sh             # base image, staged CDE payload, overlay disk
tools/vm/vmctl.py boot --ram 384 # starts headless in the background
tools/vm/vmctl.py provision      # installs Xorg + CDE runtime + CDE (once)
tools/vm/vmctl.py run 'systemctl reboot'
tools/vm/vmctl.py screenshot out/screen.png
```

- Base: Debian's official `debian-13-nocloud-amd64.qcow2`, verified
  against `SHA512SUMS`, used read-only under a qcow2 overlay.
- The CDE build is staged with `make install DESTDIR=` and attached as a
  raw tar "disk" (`/dev/vdb`); `provision.sh` unpacks it inside the VM.
- After rebuilding CDE: `build-vm.sh --payload-only`, then in the VM
  `tar -xf /dev/vdb -C /root/payload` and unpack `cde-stage.tar.gz` to `/`.
- `vmctl.py` drives the serial console (root shell) and the QEMU monitor
  (`type`, `key`, `screenshot`). Generated test passwords for `root` and
  the `tester` account are in `out/credentials`.
- A full CDE desktop fits in 384 MB of RAM (~145 MB used) and ~1.5 GB of
  disk.

Everything generated lives in `out/` (git-ignored).

## Live VMs (no disk space)

`live-vm.sh` runs other distributions' official cloud images without
downloading them: QEMU reads the image over HTTPS and keeps every block
it reads or writes in an overlay under `/tmp/clanker-live` (RAM on most
systems). Powering a VM off leaves nothing behind. One CDE build,
staged once, is shared read-only with every VM over 9p.

```sh
tools/vm/live-vm.sh stage                 # make install DESTDIR=... of cde/
tools/vm/live-vm.sh up fedora 4096 4      # also: arch opensuse ubuntu debian
tools/vm/live-vm.sh provision fedora      # Xorg, CDE's libraries, dtlogin, tester
VM_OUT=/tmp/clanker-live/fedora tools/vm/vmctl.py screenshot shot.png
tools/vm/live-vm.sh down fedora           # or: clean (all VMs, all files)
```

- Several VMs can run at once; each needs its RAM plus about 1-3 GB of
  `/tmp` for what it reads and installs.
- Passwords for `root` and `tester` are in `/tmp/clanker-live/NAME/credentials`.
- The build is made on the host's distribution; a library another
  distribution names differently is copied from the host and reported
  as `COMPAT` by `provision` (a limit of sharing one build).
- After a rebuild, `stage` again, then `provision` each VM again:
  `/usr/dt` in the VM is a copy of the share in the VM's RAM (tmpfs),
  since the self-test replaces programs there, SELinux needs labels the
  share cannot hold, and the 9p share hangs after a suspend.
- Ubuntu 26.04 needs UEFI and a SATA disk (its initrd has no virtio
  disk driver), and its image server stalls on small reads, so its
  image is fetched once into `/tmp/clanker-live`.

## Self-test

`selftest.sh` checks a running session end to end. Each check prints
PASS, FAIL or SKIP:
- session environment (PAM, D-Bus, XDG)
- loopback-only listeners, no XDMCP
- touchpad settings and hotplug (with a virtual uinput touchpad)
- laptop keys
- window snapping
- wallpapers, including PNG colours
- resolution changes
- screen lock and unlock, and lock-before-suspend
- screen-saver inhibit over D-Bus (`ssinhibit` plays a video player)
- "Show in folder" (`org.freedesktop.FileManager1`) opens dtfile views
- the compositor

Log in as `tester` at the dtlogin screen, then on the serial console
(or as root in a terminal):

```sh
tools/vm/vmctl.py run "sh /root/payload/selftest.sh PASSWORD" -t 900
```

`PASSWORD` is the test user's password from `out/credentials`.
Without it, the lock and suspend checks are skipped.

## Offline packages

If the VM keeps failing to download some packages, fetch them on the
host and pass them in with the payload:

```sh
mkdir debs && (cd debs && apt-get download xterm ...)
VM_DEBS=$PWD/debs tools/vm/build-vm.sh --payload-only
```

## A second VM

```sh
VM_OUT=$PWD/tools/vm/out-512 DISK_SIZE=32G tools/vm/build-vm.sh
VM_OUT=$PWD/tools/vm/out-512 tools/vm/vmctl.py boot --ram 512 --cpus 2
VM_OUT=$PWD/tools/vm/out-512 tools/vm/vmctl.py provision
```

`provision.sh` grows the root filesystem to fill the disk.
`qemu-img convert -O qcow2 out-512/disk.qcow2 standalone.qcow2` gives
an image without the backing file, e.g. for AQEMU or virt-manager.


## Wayland session

`sh /root/payload/selftest-wayland.sh` (as root in the VM, with cage,
xwayland and xauth installed) starts `dtwayland` for the test user on
cage's headless backend and checks the session; it stops dtlogin
first.

### By hand

The VM needs `cage`, `xwayland` and `xauth` (add their .deb files to
`VM_DEBS`). Stop dtlogin (`systemctl stop dtlogin`), log in as the
test user on the text console with `vmctl.py type`, and run
`/usr/dt/bin/dtwayland`. Clients of the inner session use `DISPLAY=:1`
and `XAUTHORITY=/run/user/UID/dtwayland-Xauthority.1`.

## Login screen

`sh /root/payload/selftest-greeter.sh` (as root in the VM) restarts
dtlogin, ending any X11 session, and checks that the login screen
comes back after SIGHUPs to dtlogin.

## An old PC (archived 32-bit Debian)

```sh
tools/vm/build-retro.sh                    # Debian 10 i386, no root needed
tools/vm/retro.sh SOURCE.tar               # Pentium III, 512 MB, IDE, VGA
VM_OUT=$PWD/tools/vm/out-retro tools/vm/vmctl.py run 'uname -a'
```

`build-retro.sh` uses `mmdebstrap --mode=unshare` with the Debian
archive (`RETRO_SUITE=stretch` for older) and `virt-make-fs`.
`retro.sh` boots it on emulated Pentium III hardware (no SSE2), with a
tarball as the second IDE disk (`tar -xf /dev/sdb`). KVM keeps it
usable; `RETRO_TCG=1` emulates the CPU fully. Build CDE inside as
usual (`./autogen.sh && ./configure && make && make install`).
