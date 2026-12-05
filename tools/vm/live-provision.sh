#!/bin/sh
# Runs as root INSIDE a live-vm.sh VM, from the shared folder (/mnt/cde).
# Installs Xorg and the libraries CDE needs with the distribution's own
# package manager, copies the shared CDE build to /usr/dt (in RAM),
# makes dtlogin the display manager and creates the "tester" account.
#
# The shared build was made on Debian 13.  A library the distribution
# does not ship under the same name (soname) is taken from the copies in
# /mnt/cde/compat and reported as COMPAT: that is a limit of sharing one
# build, not a CDE bug.
set -u
S=$(cd "$(dirname "$0")" && pwd)
TESTER_PW=${TESTER_PW:?}
. /etc/os-release

# Install what exists; a missing name must not stop the rest.
pk() {
    case $ID in
    fedora)  dnf -y -q install --setopt=install_weak_deps=False --skip-unavailable "$@" ;;
    arch)    pacman -S --noconfirm --needed "$@" || for p; do pacman -S --noconfirm --needed "$p"; done ;;
    opensuse*) zypper -n -q --gpg-auto-import-keys in --no-recommends "$@" ||
               for p; do zypper -n -q in --no-recommends "$p"; done ;;
    ubuntu|debian) DEBIAN_FRONTEND=noninteractive apt-get -y -q install --no-install-recommends "$@" ||
               for p; do DEBIAN_FRONTEND=noninteractive apt-get -y -q install --no-install-recommends "$p"; done ;;
    esac >/dev/null 2>&1
}

echo "== packages ($PRETTY_NAME)"
case $ID in
fedora)
    # Every library by soname, the way rpm records it.
    pk $(sed 's/.*/&()(64bit)/' "$S/needed.txt")
    pk xorg-x11-server-Xorg xorg-x11-drv-libinput xorg-x11-xauth ksh rpcbind \
       dbus-x11 xrdb xset xprop xrandr xdpyinfo xwininfo xinput xdotool xterm \
       polkit xorg-x11-fonts-misc xorg-x11-fonts-75dpi xorg-x11-fonts-100dpi \
       glibc-langpack-en ncompress ImageMagick python3 ;;
opensuse*)
    pk $(sed 's/.*/&()(64bit)/' "$S/needed.txt")
    pk xorg-x11-server xf86-input-libinput xauth ksh rpcbind dbus-1-x11 dbus-1-tools xrdb \
       xset xprop xrandr xdpyinfo xwininfo xinput xdotool xterm polkit \
       xorg-x11-fonts xorg-x11-fonts-core glibc-locale ncompress ImageMagick ;;
arch)
    pacman -Syu --noconfirm >/dev/null 2>&1
    pk xorg-server xf86-input-libinput xorg-xauth openmotif libxpm libxss \
       libxinerama libxmu libxi libxrandr libxft libpng libjpeg-turbo libtirpc \
       libutempter libxcrypt-compat lmdb dbus tcl rpcbind ksh xorg-xrdb \
       xorg-xset xorg-xprop xorg-xrandr xorg-xdpyinfo xorg-xwininfo \
       xorg-xinput xdotool xterm polkit xorg-fonts-misc xorg-fonts-75dpi \
       xorg-fonts-100dpi ncompress imagemagick ;;
ubuntu|debian)
    apt-get -q update >/dev/null 2>&1
    pk libxm4 libxpm4 libxss1 libxinerama1 libxmu6 libxi6 libxrandr2 libxft2 \
       libpng16-16t64 libjpeg62 libjpeg62-turbo libtirpc3t64 libutempter0 \
       libcrypt1 liblmdb0 libdbus-1-3 libtcl8.6 libuil4 libmrm4 \
       xserver-xorg-core xserver-xorg-input-libinput xauth ksh rpcbind dbus-x11 \
       x11-xserver-utils x11-utils xinput xdotool xterm polkitd xfonts-base \
       xfonts-75dpi xfonts-100dpi ncompress imagemagick libpam-systemd ;;
esac

# CDE's scripts start with #!/usr/bin/ksh.  Where /bin is not merged
# into /usr/bin, ksh may live in /bin only.  (Never link a name to
# itself: on merged systems /bin/ksh IS /usr/bin/ksh.)
if [ ! -x /usr/bin/ksh ] && [ -x /bin/ksh ]; then
    ln -s /bin/ksh /usr/bin/ksh
fi
[ -x /usr/bin/ksh ] || echo "MISSING ksh: CDE's scripts cannot run"

echo "== CDE (shared build, copied into RAM)"
# A copy in a tmpfs, not the shared folder itself: the self-test
# replaces programs in /usr/dt, SELinux needs labels the shared folder
# cannot hold, and the 9p share does not come back after a suspend
# (everything reading it hangs).  It lives in the VM's RAM, so it
# still costs no disk.  After a rebuild, run this script again.
systemctl stop dtlogin 2>/dev/null
# (earlier read-only bind mounts: detach them even if still in use)
while [ "$(findmnt -n -o FSTYPE --mountpoint /usr/dt | tail -1)" = 9p ]; do
    umount -l /usr/dt || { echo "cannot unmount the old /usr/dt"; exit 1; }
done
mkdir -p /usr/dt
mountpoint -q /usr/dt || mount -t tmpfs -o mode=755,size=512m cde-usr-dt /usr/dt
find /usr/dt -mindepth 1 -delete
cp -a "$S/stage/usr/dt/." /usr/dt/
if command -v selinuxenabled >/dev/null && selinuxenabled; then
    restorecon -R /usr/dt
fi
cp "$S/stage/etc/pam.d/dtlogin" "$S/stage/etc/pam.d/dtsession" /etc/pam.d/
mkdir -p /usr/share/xsessions
cp "$S"/stage/usr/share/xsessions/*.desktop /usr/share/xsessions/ 2>/dev/null
cp -r "$S/stage/var/dt" /var/ 2>/dev/null
install -d -m 0755 /var/dt /var/dt/appconfig
install -d -m 1777 /var/dt/appconfig/appmanager /var/dt/tmp
command -v restorecon >/dev/null && restorecon -R /etc/pam.d /var/dt /usr/share/xsessions 2>/dev/null
if command -v selinuxenabled >/dev/null && selinuxenabled; then
    pk policycoreutils-python-utils
    /usr/dt/bin/cde-selinux-labels
fi
echo /usr/dt/lib >/etc/ld.so.conf.d/cde.conf
ldconfig

# Libraries still missing: use the Debian 13 copies.
missing=$(find /usr/dt -type f -perm -u+x -exec sh -c \
    'ldd "$1" 2>/dev/null | sed -n "s/^[[:space:]]*\([^ ]*\) => not found.*/\1/p"' _ {} \; | sort -u)
if [ -n "$missing" ]; then
    mkdir -p /usr/local/lib/cde-compat
    for l in $missing; do
        if [ -e "$S/compat/$l" ]; then
            cp -L "$S/compat/$l" /usr/local/lib/cde-compat/
            echo "COMPAT  $l (from Debian 13)"
        fi
    done
    echo /usr/local/lib/cde-compat >/etc/ld.so.conf.d/cde-compat.conf
    ldconfig
fi
find /usr/dt -type f -perm -u+x -exec sh -c \
    'ldd "$1" 2>/dev/null | grep -q "not found" && echo "MISSING ${1##*/}: $(ldd "$1" | grep "not found" | awk "{print \$1}" | tr "\n" " ")"' _ {} \;

echo "== dtlogin"
cat >/etc/systemd/system/dtlogin.service <<'EOF'
[Unit]
Description=CDE login service
Requires=rpcbind.service
After=systemd-user-sessions.service rpcbind.service

[Service]
ExecStart=/usr/dt/bin/dtlogin -nodaemon

[Install]
Alias=display-manager.service
EOF
ln -sf /etc/systemd/system/dtlogin.service /etc/systemd/system/display-manager.service
systemctl daemon-reload
systemctl enable --now rpcbind.socket rpcbind.service >/dev/null 2>&1
systemctl set-default graphical.target >/dev/null 2>&1

id tester >/dev/null 2>&1 || useradd -m -s /bin/bash tester
printf 'tester:%s\n' "$TESTER_PW" | chpasswd

systemctl start dtlogin
sleep 8
systemctl is-active dtlogin && pgrep -a Xorg | head -1
echo "LIVE_PROVISION_OK"
