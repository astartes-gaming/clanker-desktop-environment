# Installing on your distribution

Clanker installs in `/usr/dt`, like CDE always has. The fastest way is a
ready-made package from the
[releases](https://github.com/astartes-gaming/clanker-desktop-environment/releases)
(Debian, Ubuntu, Fedora and a generic Linux tarball). Building from
source works on all the distributions below; each one was built, logged
into with dtlogin and put through the self-test in a VM (see
[[Compatibility]]).

## 1. Build dependencies

### Debian, Ubuntu

```sh
sudo apt install build-essential autoconf automake libtool pkgconf \
    libxt-dev libxmu-dev libxinerama-dev libxpm-dev libmotif-dev \
    libxaw7-dev libx11-dev libxext-dev libxrender-dev libxau-dev \
    libice-dev libsm-dev libxdmcp-dev libxss-dev libxi-dev libxrandr-dev \
    libpng-dev libjpeg-dev libtirpc-dev rpcsvc-proto libutempter-dev \
    libpam-dev libcrypt-dev liblmdb-dev libdbus-1-dev tcl-dev locales-all \
    opensp flex bison ksh m4 ncompress x11-xserver-utils xfonts-utils xbitmaps
```

### Fedora

```sh
sudo dnf install autoconf automake libtool gcc gcc-c++ make bison flex m4 \
    pkgconf-pkg-config cpp diffutils file patch perl-interpreter python3 \
    bdftopcf mkfontscale xrdb ksh ncompress opensp rpcgen tcl-devel \
    motif-devel libXt-devel libXmu-devel libXinerama-devel libXpm-devel \
    libXaw-devel libX11-devel libXext-devel libXrender-devel libXau-devel \
    libICE-devel libSM-devel libXdmcp-devel libXScrnSaver-devel \
    libXi-devel libXrandr-devel libXft-devel freetype-devel libpng-devel \
    libjpeg-turbo-devel libtirpc-devel libutempter-devel pam-devel \
    libxcrypt-devel lmdb-devel dbus-devel xorg-x11-proto-devel \
    glibc-langpack-en sessreg rpcbind dbus-x11 \
    xorg-x11-fonts-misc xorg-x11-fonts-75dpi xorg-x11-fonts-100dpi
```

SELinux can stay enforcing. `sudo make install` labels dtlogin as a
display manager (`/usr/dt/bin/cde-selinux-labels`; install
`policycoreutils-python-utils` first so the labels survive a relabel),
and dtlogin's PAM file gives the session the user's SELinux context
(`pam_selinux`). openSUSE Tumbleweed enforces SELinux too and gets the
same labels.

### Arch Linux

```sh
sudo pacman -S --needed base-devel autoconf automake libtool pkgconf \
    bison flex m4 python xorg-bdftopcf xorg-mkfontscale xorg-xrdb ksh \
    ncompress opensp rpcsvc-proto tcl openmotif libxt libxmu libxinerama \
    libxpm libxaw libx11 libxext libxrender libxau libice libsm libxdmcp \
    libxss libxi libxrandr libxft freetype2 libpng libjpeg-turbo libtirpc \
    libutempter pam libxcrypt lmdb dbus xorgproto xbitmaps xorg-sessreg \
    rpcbind xorg-fonts-misc xorg-fonts-75dpi xorg-fonts-100dpi
```

`ksh` is the AT&T Korn shell from `extra`; CDE's scripts need it.

### openSUSE Tumbleweed

```sh
sudo zypper install autoconf automake libtool gcc gcc-c++ make bison \
    flex m4 pkgconf cpp diffutils file patch perl python3 bdftopcf \
    mkfontscale xrdb ksh ncompress opensp rpcgen tcl-devel motif-devel \
    libXt-devel libXmu-devel libXinerama-devel libXpm-devel libXaw-devel \
    libX11-devel libXext-devel libXrender-devel libXau-devel libICE-devel \
    libSM-devel libXdmcp-devel libXss-devel libXi-devel libXrandr-devel \
    libXft-devel freetype2-devel libpng16-devel libjpeg8-devel \
    libtirpc-devel pam-devel libxcrypt-devel lmdb-devel dbus-1-devel \
    xorgproto-devel xbitmaps-devel sessreg glibc-locale rpcbind \
    xorg-x11-fonts xorg-x11-fonts-core
```

openSUSE ships no `libutempter`; Clanker builds without it.
Clanker also ships the Motif cursor bitmaps (`X11/bitmaps/xm_*`) that
openSUSE's `motif-devel` leaves out, and finds `libpng16` through
pkg-config, so no workarounds are needed.

### Gentoo

```sh
emerge --ask dev-build/autoconf dev-build/automake dev-build/libtool \
    sys-devel/bison sys-devel/flex sys-devel/m4 app-shells/ksh \
    app-arch/ncompress app-text/opensp net-libs/rpcsvc-proto dev-lang/tcl \
    x11-libs/motif x11-libs/libXt x11-libs/libXmu x11-libs/libXinerama \
    x11-libs/libXpm x11-libs/libXaw x11-libs/libXScrnSaver x11-libs/libXi \
    x11-libs/libXrandr x11-libs/libXft media-libs/libpng \
    media-libs/libjpeg-turbo net-libs/libtirpc sys-libs/libutempter \
    dev-db/lmdb sys-apps/dbus x11-misc/xbitmaps x11-apps/xrdb \
    x11-apps/mkfontscale x11-apps/bdftopcf x11-apps/sessreg net-nds/rpcbind \
    media-fonts/font-misc-misc media-fonts/font-adobe-75dpi \
    media-fonts/font-adobe-100dpi dev-vcs/git
```

## 2. Build and install

```sh
cd cde
./autogen.sh
./configure
make -j"$(nproc)"
sudo make install
```

### Updating later

`make install` remembers this build directory, so later you can update
the desktop from **Settings > Updates > Update Desktop from Source...**,
or by running `dtupdate` in a terminal. It shows the new changes, asks,
pulls them, rebuilds as you (at low priority, with as many jobs as the
memory allows, so a small laptop stays usable) and runs only
`make install` as root. A failed build leaves the installed desktop as
it was; the log is in `~/.dt/update.log`.

## 3. Recommended runtime packages

These are optional, but the matching feature silently turns itself off
without them:

| Package | What it enables |
|---|---|
| `xprop`, `dbus-send`, `dbus-monitor` (x11-utils / xprop, dbus; `dbus-1-tools` on openSUSE, `dbus-tools` on Fedora) | Locking the screen before suspend (`dtsleeplock`) |
| `polkit` | The suspend "delay" inhibitor that lets the lock finish first |
| `xsettingsd` | GTK applications change colors at once |
| `dunst` | Notifications in the CDE colors |
| `xdg-desktop-portal`, `xdg-desktop-portal-gtk` | File dialogs and settings for Flatpak applications ([[Flatpak, portals and theming]]) |
| `picom` | The compositor |
| `dex` | XDG autostart |

## 4. Log in

Use dtlogin, or pick **CLDE** in your current display manager. The
[README](https://github.com/astartes-gaming/clanker-desktop-environment#log-in)
has the commands.

The session uses your system language. Where CDE has no translation for
it (for example `es_ES.UTF-8` or `C.UTF-8`), CDE's own programs show
English and everything else, window titles included, keeps UTF-8.
