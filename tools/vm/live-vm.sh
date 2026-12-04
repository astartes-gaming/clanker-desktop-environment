#!/bin/sh
# Throwaway test VMs that use no disk space.
#
#   tools/vm/live-vm.sh stage              make install the CDE build (cde/)
#                                          into $LIVE/share/stage (shared by all VMs)
#   tools/vm/live-vm.sh up DISTRO [RAM_MB] [CPUS]
#                                          boot DISTRO: fedora arch opensuse
#                                          ubuntu debian gentoo
#   tools/vm/live-vm.sh provision DISTRO   install Xorg + CDE's libraries in
#                                          the VM and mount the shared CDE build
#   tools/vm/live-vm.sh down DISTRO        power it off; everything it wrote is gone
#   tools/vm/live-vm.sh clean              all VMs off, $LIVE removed
#   VM_OUT=$LIVE/DISTRO tools/vm/vmctl.py run|screenshot|type|key ...
#
# The distribution's official cloud image is read over HTTPS (QEMU's
# curl driver), never downloaded to disk.  Every block the VM reads or
# writes is kept in a qcow2 overlay in $LIVE, which defaults to /tmp
# (RAM on most systems), so powering the VM off leaves nothing behind.
# The CDE build is shared read-only over 9p and mounted on /usr/dt in
# every VM: rebuild, "live-vm.sh stage", and all VMs see the new files.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
TOP=$(cd "$HERE/../.." && pwd)
LIVE=${LIVE:-/tmp/clanker-live}
SHARE=$LIVE/share
PORT=${SEED_PORT:-8765}

image_url() {
    case $1 in
    fedora)   echo https://download.fedoraproject.org/pub/fedora/linux/releases/45/Cloud/x86_64/images/Fedora-Cloud-Base-Generic-45-1.4.x86_64.qcow2 ;;
    arch)     echo https://geo.mirror.pkgbuild.com/images/latest/Arch-Linux-x86_64-cloudimg.qcow2 ;;
    opensuse) echo https://download.opensuse.org/tumbleweed/appliances/openSUSE-Tumbleweed-Minimal-VM.x86_64-Cloud.qcow2 ;;
    ubuntu)   echo https://cloud-images.ubuntu.com/resolute/current/resolute-server-cloudimg-amd64.img ;;
    debian)   echo https://cloud.debian.org/images/cloud/trixie/latest/debian-13-genericcloud-amd64.qcow2 ;;
    gentoo)   # the weekly build: its name changes, the index names it
        g=https://distfiles.gentoo.org/releases/amd64/autobuilds
        echo "$g/$(curl -fsSL "$g/latest-di-amd64-cloudinit.txt" |
            awk '/\.qcow2/ {print $1; exit}')" ;;
    *) echo "unknown distribution: $1" >&2; exit 2 ;;
    esac
}

seed_server() {
    # cloud-init's NoCloud seed for every VM, from 127.0.0.1 only
    # (the VMs reach it as 10.0.2.2).
    if [ -f "$LIVE/seed.pid" ] && kill -0 "$(cat "$LIVE/seed.pid")" 2>/dev/null; then
        return
    fi
    python3 -m http.server "$PORT" --bind 127.0.0.1 --directory "$LIVE/seed" \
        >"$LIVE/seed.log" 2>&1 &
    echo $! >"$LIVE/seed.pid"
}

up() {
    name=$1 ram=${2:-4096} cpus=${3:-4}
    vm=$LIVE/$name
    [ -d "$SHARE/stage/usr/dt" ] || { echo "run '$0 stage' first" >&2; exit 1; }
    if [ -f "$vm/qemu.pid" ] && kill -0 "$(cat "$vm/qemu.pid")" 2>/dev/null; then
        echo "$name is already running"; return
    fi
    mkdir -p "$vm" "$LIVE/seed/$name"
    rm -f "$vm/serial.sock" "$vm/monitor.sock" "$vm/disk.qcow2"
    # Resolve mirror redirects once, so each read goes straight to a mirror.
    url=$(curl -fsSIL -o /dev/null -w '%{url_effective}' "$(image_url "$name")")
    [ -f "$vm/credentials" ] || printf 'rootpw=%s\n' \
        "$(head -c 12 /dev/urandom | base64 | tr -d '/+=')" >"$vm/credentials"
    pw=$(sed -n 's/^rootpw=//p' "$vm/credentials")
    cat >"$LIVE/seed/$name/user-data" <<EOF
#cloud-config
disable_root: false
ssh_pwauth: false
chpasswd:
  expire: false
  users:
    - {name: root, password: "$pw", type: text}
growpart: {mode: auto, devices: ['/']}
EOF
    printf 'instance-id: live-%s-%s\nlocal-hostname: live-%s\n' \
        "$name" "$(date +%s)" "$name" >"$LIVE/seed/$name/meta-data"
    seed_server
    # Copy-on-read: each block is fetched once, then served from RAM.
    backing="json:{\"file.driver\":\"https\",\"file.url\":\"$url\",\"file.readahead\":\"4M\",\"file.timeout\":60}"
    case $name in ubuntu)
        # cloud-images.ubuntu.com stalls on many small reads (the boot
        # froze in the initrd): fetch the whole image into $LIVE instead.
        [ -f "$LIVE/$name.img" ] || curl -fsSL -o "$LIVE/$name.img" "$url"
        backing=$LIVE/$name.img ;;
    esac
    qemu-img create -q -f qcow2 -F qcow2 -b "$backing" "$vm/disk.qcow2" 24G
    # Ubuntu 26.04's and Gentoo's images boot only with UEFI (its
    # variables live in RAM too); Ubuntu's initrd has no virtio disk
    # driver: use SATA there.
    fw= disk_if=virtio
    case $name in ubuntu|gentoo)
        cp /usr/share/OVMF/OVMF_VARS_4M.fd "$vm/vars.fd"
        fw="-drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd -drive if=pflash,format=raw,file=$vm/vars.fd" ;;
    esac
    case $name in ubuntu) disk_if=ide ;; esac
    # shellcheck disable=SC2086
    qemu-system-x86_64 -enable-kvm -cpu host -machine q35 $fw \
        -smp "$cpus" -m "$ram" -name "live-$name" \
        -drive "file=$vm/disk.qcow2,if=${DISK_IF:-$disk_if},format=qcow2,copy-on-read=on,discard=unmap" \
        -virtfs "local,path=$SHARE,mount_tag=cde,security_model=none,readonly=on" \
        -nic user,model=virtio-net-pci \
        -smbios "type=1,serial=ds=nocloud;s=http://10.0.2.2:$PORT/$name/" \
        -vga std -display none \
        -serial "unix:$vm/serial.sock,server=on,wait=off" \
        -monitor "unix:$vm/monitor.sock,server=on,wait=off" \
        -pidfile "$vm/qemu.pid" -daemonize
    echo "$name: up ($ram MB, $cpus CPUs); VM_OUT=$vm tools/vm/vmctl.py run ..."
}

down() {
    vm=$LIVE/$1
    if [ -f "$vm/qemu.pid" ]; then
        kill "$(cat "$vm/qemu.pid")" 2>/dev/null || true
    fi
    rm -rf "$vm" "$LIVE/seed/$1"
}

case ${1:-} in
stage)
    mkdir -p "$SHARE"
    rm -rf "$SHARE/stage.new"
    make -C "$TOP/cde" install DESTDIR="$SHARE/stage.new" >"$LIVE/install.log" 2>&1 ||
        { tail "$LIVE/install.log"; exit 1; }
    rm -rf "$SHARE/stage"
    mv "$SHARE/stage.new" "$SHARE/stage"
    # Libraries the build needs from the system (by soname), and this
    # system's copies of them for VMs whose distribution names them
    # differently (live-provision.sh reports each one it uses).
    find "$SHARE/stage" -type f \( -perm -u+x -o -name '*.so*' \) -exec sh -c \
        'readelf -d "$1" 2>/dev/null | sed -n "s/.*NEEDED.*\[\(.*\)\]/\1/p"' _ {} \; |
        sort -u | grep -vE '^lib(Dt|tt|csa)' >"$SHARE/needed.txt"
    rm -rf "$SHARE/compat"; mkdir -p "$SHARE/compat"
    grep -vE '^(libc|libm|libgcc_s|libstdc\+\+|ld-linux.*)\.so' "$SHARE/needed.txt" |
    while read -r l; do
        f=$(PATH=$PATH:/sbin:/usr/sbin ldconfig -p | awk -v l="$l" '$1 == l && /x86-64/ {print $NF; exit}')
        [ -n "$f" ] && cp -L "$f" "$SHARE/compat/$l"
    done
    # The self-test and its helpers (binaries built with the test VM).
    mkdir -p "$SHARE/selftest"
    cp "$HERE"/selftest*.sh "$HERE"/*.py "$SHARE/selftest/"
    for f in ssinhibit wsmbackdrop selftest.png; do
        [ -f "$HERE/out/payload/$f" ] && cp "$HERE/out/payload/$f" "$SHARE/selftest/"
    done
    cp "$HERE/live-provision.sh" "$SHARE/"
    du -sh "$SHARE"
    ;;
up)        shift; up "$@" ;;
provision)
    vm=$LIVE/$2
    grep -q '^testerpw=' "$vm/credentials" || printf 'testerpw=%s\n' \
        "$(head -c 9 /dev/urandom | base64 | tr -d '/+=')" >>"$vm/credentials"
    tpw=$(sed -n 's/^testerpw=//p' "$vm/credentials")
    # SELinux: label the shared files as ordinary programs (bin_t).
    VM_OUT=$vm exec "$HERE/vmctl.py" run \
        "mkdir -p /mnt/cde; ctx=; [ -e /sys/fs/selinux/enforce ] && ctx=,context=system_u:object_r:bin_t:s0; mountpoint -q /mnt/cde || mount -t 9p -o trans=virtio,version=9p2000.L,ro,msize=1048576\$ctx cde /mnt/cde && TESTER_PW='$tpw' sh /mnt/cde/live-provision.sh 2>&1 | tail -30" \
        -t "${3:-2400}"
    ;;
down)      down "$2" ;;
clean)
    for d in "$LIVE"/*/qemu.pid; do
        [ -f "$d" ] && kill "$(cat "$d")" 2>/dev/null || true
    done
    [ -f "$LIVE/seed.pid" ] && kill "$(cat "$LIVE/seed.pid")" 2>/dev/null || true
    rm -rf "$LIVE"
    ;;
*) sed -n '2,13p' "$0"; exit 2 ;;
esac
