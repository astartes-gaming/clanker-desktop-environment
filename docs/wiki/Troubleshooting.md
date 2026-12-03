# Troubleshooting

The [User Guide](https://github.com/astartes-gaming/clanker-desktop-environment/blob/master/docs/USER-GUIDE.md#troubleshooting)
covers everyday problems. This page lists what the cross-distribution
tests turned up.

## First look

- `~/.dt/errorlog`: the session's log.
- `~/.dt/startlog`: what `Xsession` ran at login.
- `journalctl -b -u dtlogin`: the login screen.
- `journalctl --user -b`: D-Bus- and systemd-started services (portals,
  notifications).

## A feature silently does nothing

| Symptom | Cause | Fix |
|---|---|---|
| The screen doesn't lock before suspend | `dtsleeplock` needs `xprop`, `dbus-send` and `dbus-monitor` and exits quietly without them | Install `xprop` (x11-utils on Debian) and the D-Bus tools |
| The lock appears only after waking up | No polkit: logind refuses the "delay" inhibitor | Install `polkit` |
| GTK applications keep the old colors until restarted | `xsettingsd` isn't installed | Install `xsettingsd` |
| Notifications look like another desktop's | Another notification server claimed the D-Bus name first | Install `dunst`; `DT_NO_NOTIFY=1` starts none |
| Flatpak file dialogs are missing or slow | No `xdg-desktop-portal-gtk` | Install it (see [[Flatpak, portals and theming]]) |

## Language and window titles

If window titles are cut at the first accented letter or dash, the
session is running with `LANG=C`. Clanker now keeps any locale your
system has installed. Check with `locale -a`, and generate the locale
(`locale-gen`, `glibc-langpack-*`) if it's missing.

## The login screen comes back after a correct password

| Cause | How to tell | Fix |
|---|---|---|
| SELinux (Fedora, openSUSE Tumbleweed, RHEL): dtlogin isn't labeled as a display manager | `ls -Z /usr/dt/bin/dtlogin` shows `bin_t`; `journalctl -b \| grep AVC` shows `denied { transition }` for Xsession | `sudo /usr/dt/bin/cde-selinux-labels` (packages and `make install` run it for you) |
| An older Clanker without `sessreg` installed | `/var/dt/Xerrors` says `sessreg: not found` | Update Clanker, or install `sessreg` |
| No Korn shell | `/var/dt/Xerrors` says `Can not execute /usr/dt/config/Xstartup` | Install `ksh` |

## Fedora / SELinux

dtlogin must run as `xdm_t`, like gdm and lightdm
(`ps -eZ | grep dtlogin`). `cde-selinux-labels` sets that up: it labels
`/usr/dt/bin/dtlogin` `xdm_exec_t` and `/var/dt` `xdm_var_lib_t`, with
`semanage` when it's installed (policycoreutils-python-utils, so the
labels survive a relabel) and `chcon` otherwise.

The session should run in your user's SELinux context:

```sh
id -Z      # unconfined_u:unconfined_r:unconfined_t:... is right
```

`system_u:system_r:unconfined_service_t` means an old dtlogin PAM file
without `pam_selinux`; reinstall Clanker or copy the new
`/etc/pam.d/dtlogin`.

## Tiled windows and the Front Panel

Side tiles (Super+Left/Right) stop above the Front Panel. Maximize
(Super+Up) still covers the whole screen, as in classic CDE. With
Front Panel auto-hide on, tiles use the full height.

## Graphics in VMs

Without GPU acceleration (QEMU `-vga std`, cloud images) Mesa's
llvmpipe draws OpenGL and lavapipe draws Vulkan, in software. 2D games
and desktop effects run, 3D games run slowly. Gentoo's cloud kernel has
no DRM driver at all; use the `dummy` Xorg driver there.
