#!/bin/sh
# vm.sh - throwaway Debian 13 QEMU VMs for testing CLDE without root on
# the host.  Everything runs as the calling user; root is only used
# INSIDE the guest (passwordless sudo for the guest user "clde").
#
#   vm.sh create NAME          base image (downloaded once, checksum
#                              verified) + qcow2 overlay + cloud-init seed
#   vm.sh start NAME           boot it (KVM if /dev/kvm is writable, else
#                              TCG), wait for SSH and for cloud-init
#   vm.sh ssh NAME [CMD...]    shell or command in the guest as "clde"
#   vm.sh sync NAME DIR [DEST] copy a host directory (e.g. a worktree)
#                              into the guest (default DEST: ~/src/<basename>)
#   vm.sh get NAME GUESTPATH HOSTPATH   copy a file back to the host
#   vm.sh install NAME TREE    install a host-built tree in the guest: TREE
#                              is a "make install DESTDIR=..." directory or
#                              a tarball of one; it is unpacked over the
#                              guest's /, the Debian packages its binaries
#                              need are installed, and the run driver is
#                              copied to ~/driver.sh (use CLDE_BIN=/usr/dt/bin)
#   vm.sh swap NAME [MIB]      add (or grow to) a swap file in the guest
#   vm.sh stop NAME            power off; kills only the PID in its pidfile
#   vm.sh destroy NAME         stop and delete the VM's directory
#   vm.sh list                 VMs, their state and SSH port
#
# Layout (all under ${CLDE_VM_DIR:-~/.cache/clde-vm}):
#   base/debian-13-genericcloud-amd64.qcow2   shared read-only backing file
#   ssh/id_ed25519                            our own key, used for all VMs
#   vms/NAME/{disk.qcow2,seed.iso,pid,port,console.log}
#
# Networking is QEMU user mode: the guest can reach the internet (apt),
# and only its SSH port is forwarded, to 127.0.0.1 on the host.
#
# Environment: CLDE_VM_MEM (MiB, default 512), CLDE_VM_CPUS (default 2),
# CLDE_VM_DISK (overlay size, default 20G), CLDE_VM_CPU (QEMU -cpu, default
# "host" under KVM, "max" under TCG; e.g. "Conroe" for an old CPU).
# Read at create time: CLDE_VM_SWAP (swap file in MiB, default 1024, 0 for
# none) and CLDE_VM_PACKAGES ("runtime", the default: X tools to run and
# test an installed build; "build": also the compilers and -dev packages,
# for the rare test that must compile inside the guest).
#
# Host protection: start refuses to boot a second VM while any
# qemu-system process of this user runs (CLDE_VM_ALLOW_MANY=1 overrides),
# and refuses when the host's MemAvailable is below the VM's RAM plus
# 1 GiB (CLDE_VM_FORCE=1 overrides).  Don't compile inside a 512 MiB
# guest: build on the host with DESTDIR and use "install".
#
# This never touches libvirt or any VM it did not create (e.g. a
# virt-manager VM such as "clanker-cde").
set -u

top=${CLDE_VM_DIR:-$HOME/.cache/clde-vm}
base_url=https://cloud.debian.org/images/cloud/trixie/latest
base_name=debian-13-genericcloud-amd64.qcow2
base=$top/base/$base_name
key=$top/ssh/id_ed25519

die() { echo "vm.sh: $*" >&2; exit 1; }
say() { echo "vm.sh: $*" >&2; }

vmdir() {
    case $1 in
        ''|*[!A-Za-z0-9_-]*) die "bad VM name '$1' (letters, digits, - and _)" ;;
    esac
    echo "$top/vms/$1"
}

# PID of a running VM, or nothing.  The pidfile is written by QEMU itself;
# we also check that the process is still a qemu-system-x86_64, so a stale
# pidfile never makes us signal an unrelated process.
vmpid() {
    d=$(vmdir "$1")
    [ -f "$d/pid" ] || return 0
    p=$(cat "$d/pid")
    case $p in ''|*[!0-9]*) return 0 ;; esac
    if [ -r "/proc/$p/comm" ]; then
        [ "$(cat "/proc/$p/comm")" = qemu-system-x86 ] && echo "$p"
    elif kill -0 "$p" 2>/dev/null; then
        echo "$p"
    fi
}

ssh_opts() {
    echo "-i $key -o IdentitiesOnly=yes -o StrictHostKeyChecking=no" \
         "-o UserKnownHostsFile=/dev/null -o LogLevel=ERROR" \
         "-o ConnectTimeout=5 -o ServerAliveInterval=30"
}

# ---- base image: download once, verify against Debian's SHA512SUMS ----
fetch_base() {
    mkdir -p "$top/base"
    sums=$top/base/SHA512SUMS
    curl -fsSL -o "$sums.new" "$base_url/SHA512SUMS" || die "cannot fetch SHA512SUMS"
    want=$(awk -v f="$base_name" '$2 == f { print $1 }' "$sums.new")
    [ -n "$want" ] || die "$base_name not listed in SHA512SUMS"
    if [ -f "$base" ] && [ -f "$base.sha512" ] && [ "$(cat "$base.sha512")" = "$want" ]; then
        rm -f "$sums.new"
        return 0
    fi
    if [ -f "$base" ]; then
        # "latest" moved on; keep the old image while overlays use it
        say "a newer $base_name exists; keeping the cached one (delete it to refresh)"
        rm -f "$sums.new"
        return 0
    fi
    say "downloading $base_url/$base_name"
    curl -fL -sS -o "$base.part" "$base_url/$base_name" || die "download failed"
    have=$(sha512sum "$base.part" | awk '{ print $1 }')
    [ "$have" = "$want" ] || { rm -f "$base.part"; die "checksum mismatch"; }
    mv "$base.part" "$base"
    chmod a-w "$base"
    echo "$want" > "$base.sha512"
    mv "$sums.new" "$sums"
    say "verified sha512 $want"
}

ensure_key() {
    [ -f "$key" ] && return 0
    mkdir -p "$top/ssh" && chmod 700 "$top/ssh"
    ssh-keygen -q -t ed25519 -N '' -C clde-vm -f "$key" || die "ssh-keygen failed"
}

# What the guest needs to run and test an installed CLDE: X server and
# driver tools, fonts, ksh, and Motif.  "install" adds whatever else the
# installed binaries link against.
packages_runtime="ksh tcl libxm4 xvfb xdotool x11-apps x11-utils
x11-xserver-utils imagemagick dbus dbus-x11 rpcbind xbitmaps xfonts-base
xfonts-75dpi xfonts-100dpi fonts-dejavu-core locales rsync gdb ncompress"

# Build dependencies (CLDE_VM_PACKAGES=build): CI's Debian/Ubuntu build
# list (see SKILL.md) plus what building Motif from git needs.
packages_build="autoconf automake bison build-essential file flex g++ git
libcrypt-dev libdbus-1-dev libfreetype6-dev libjpeg-dev liblmdb-dev
libmotif-dev libpam0g-dev libssl-dev libtirpc-dev libtool libutempter-dev
libx11-dev libxaw7-dev libxft-dev libxinerama-dev libxmu-dev libxpm-dev
libxrender-dev libxss-dev libxt-dev m4 opensp patch python3 tcl-dev
x11proto-fonts-dev rpcsvc-proto pkg-config libfontconfig-dev libpng-dev
libxext-dev libxrandr-dev libxcursor-dev"

make_seed() {
    d=$1 name=$2
    swap=${CLDE_VM_SWAP:-1024}
    case $swap in ''|*[!0-9]*) die "CLDE_VM_SWAP must be MiB (0 for none)" ;; esac
    case ${CLDE_VM_PACKAGES:-runtime} in
        runtime) pkgs=$packages_runtime ;;
        build)   pkgs="$packages_runtime $packages_build" ;;
        *) die "CLDE_VM_PACKAGES must be runtime or build" ;;
    esac
    mkdir -p "$d/seed"
    pub=$(cat "$key.pub")
    cat > "$d/seed/meta-data" <<EOF
instance-id: clde-$name
local-hostname: $name
EOF
    {
        echo '#cloud-config'
        echo 'users:'
        echo '  - name: clde'
        echo '    shell: /bin/bash'
        echo '    sudo: "ALL=(ALL) NOPASSWD:ALL"'
        echo '    lock_passwd: true'
        echo '    ssh_authorized_keys:'
        echo "      - $pub"
        echo 'ssh_pwauth: false'
        # swap before the packages (cloud-init's mounts module runs
        # first), so apt fits in a 512 MiB guest
        if [ "$swap" -gt 0 ]; then
            echo 'swap:'
            echo '  filename: /swapfile'
            echo "  size: $((swap * 1048576))"
            echo "  maxsize: $((swap * 1048576))"
        fi
        echo 'apt:'
        echo '  conf: |'
        echo '    APT::Install-Recommends "false";'
        echo 'package_update: true'
        echo 'packages:'
        for p in $pkgs; do echo "  - $p"; done
        echo 'runcmd:'
        echo '  - [sh, -c, "sed -i s/^#.*en_US.UTF-8/en_US.UTF-8/ /etc/locale.gen && locale-gen"]'
        echo '  - [touch, /var/lib/clde-ready]'
    } > "$d/seed/user-data"
    if command -v genisoimage >/dev/null 2>&1; then
        genisoimage -quiet -output "$d/seed.iso" -volid cidata -joliet -rock \
            "$d/seed/user-data" "$d/seed/meta-data" || die "genisoimage failed"
    elif command -v xorriso >/dev/null 2>&1; then
        xorriso -as mkisofs -quiet -o "$d/seed.iso" -V cidata -J -r \
            "$d/seed/user-data" "$d/seed/meta-data" || die "xorriso failed"
    else
        die "need genisoimage or xorriso for the cloud-init seed"
    fi
}

free_port() {
    p=2301
    while [ $p -lt 2400 ]; do
        used=0
        for f in "$top"/vms/*/port; do
            [ -f "$f" ] && [ "$(cat "$f")" = $p ] && used=1
        done
        if [ $used = 0 ] && ! (exec 3<>/dev/tcp/127.0.0.1/$p) 2>/dev/null; then
            # /dev/tcp is a bash/ksh feature; under dash the test above
            # always "fails", so also ask ss when it exists
            if ! command -v ss >/dev/null 2>&1 || \
               ! ss -ltn 2>/dev/null | awk '{ print $4 }' | grep -q ":$p\$"; then
                echo $p; return
            fi
        fi
        p=$((p + 1))
    done
    die "no free port in 2301-2399"
}

cmd_create() {
    [ $# -eq 1 ] || die "usage: vm.sh create NAME"
    d=$(vmdir "$1")
    [ -e "$d" ] && die "$1 already exists ($d)"
    fetch_base
    ensure_key
    mkdir -p "$d"
    qemu-img create -q -f qcow2 -F qcow2 -b "$base" "$d/disk.qcow2" \
        "${CLDE_VM_DISK:-20G}" || die "qemu-img failed"
    make_seed "$d" "$1"
    free_port > "$d/port"
    say "created $1 (ssh port $(cat "$d/port")); now: vm.sh start $1"
}

cmd_start() {
    [ $# -eq 1 ] || die "usage: vm.sh start NAME"
    d=$(vmdir "$1")
    [ -f "$d/disk.qcow2" ] || die "no VM $1 (vm.sh create $1)"
    if [ -n "$(vmpid "$1")" ]; then say "$1 already running"; return 0; fi
    mem=${CLDE_VM_MEM:-512}
    case $mem in ''|*[!0-9]*) die "CLDE_VM_MEM must be MiB" ;; esac
    # one VM at a time on this host (it has frozen from overload before)
    if [ "${CLDE_VM_ALLOW_MANY:-0}" != 1 ]; then
        other=$(pgrep -u "$(id -u)" qemu-system 2>/dev/null | tr '\n' ' ' | sed 's/ $//')
        [ -z "$other" ] || die "a VM is already running (qemu pid $other); stop it first or set CLDE_VM_ALLOW_MANY=1"
    fi
    avail=$(awk '/^MemAvailable:/ { print int($2 / 1024) }' /proc/meminfo 2>/dev/null)
    if [ -n "$avail" ] && [ "$avail" -lt $((mem + 1024)) ] &&
       [ "${CLDE_VM_FORCE:-0}" != 1 ]; then
        die "host has only $avail MiB available (need $mem + 1024); wait, or CLDE_VM_FORCE=1"
    fi
    port=$(cat "$d/port")
    # /dev/kvm access often comes from a logind seat ACL, which goes away
    # when the user is only logged in remotely: fall back to TCG then.
    if [ -w /dev/kvm ]; then
        accel="-enable-kvm" cpu=${CLDE_VM_CPU:-host}
    else
        accel="-accel tcg,thread=multi" cpu=${CLDE_VM_CPU:-max}
        say "/dev/kvm not writable: using TCG (slow)"
    fi
    rm -f "$d/pid"
    # shellcheck disable=SC2086
    qemu-system-x86_64 $accel -cpu "$cpu" -name "clde-$1" \
        -m "$mem" -smp "${CLDE_VM_CPUS:-2}" \
        -drive file="$d/disk.qcow2",if=virtio,format=qcow2,discard=unmap \
        -drive file="$d/seed.iso",if=virtio,format=raw,readonly=on \
        -netdev user,id=n0,hostfwd=tcp:127.0.0.1:"$port"-:22 \
        -device virtio-net-pci,netdev=n0 \
        -display none -serial file:"$d/console.log" -monitor none \
        -daemonize -pidfile "$d/pid" || die "qemu failed to start"
    say "started $1 (pid $(cat "$d/pid"), ssh 127.0.0.1:$port); waiting for SSH"
    i=0
    # shellcheck disable=SC2046
    until ssh $(ssh_opts) -p "$port" clde@127.0.0.1 true 2>/dev/null; do
        i=$((i + 1))
        [ $i -gt 120 ] && die "no SSH after 10 minutes; see $d/console.log"
        [ -n "$(vmpid "$1")" ] || die "qemu exited; see $d/console.log"
        sleep 5
    done
    say "SSH up; waiting for cloud-init (first boot installs packages)"
    # shellcheck disable=SC2046
    ssh $(ssh_opts) -p "$port" clde@127.0.0.1 \
        'cloud-init status --wait >/dev/null 2>&1; test -f /var/lib/clde-ready' ||
        say "cloud-init did not finish cleanly: vm.sh ssh $1 cloud-init status --long"
    say "$1 ready"
}

cmd_ssh() {
    [ $# -ge 1 ] || die "usage: vm.sh ssh NAME [CMD...]"
    d=$(vmdir "$1"); shift
    [ -f "$d/port" ] || die "no such VM"
    # shellcheck disable=SC2046
    exec ssh $(ssh_opts) -p "$(cat "$d/port")" clde@127.0.0.1 "$@"
}

cmd_sync() {
    [ $# -ge 2 ] || die "usage: vm.sh sync NAME HOSTDIR [GUESTDIR]"
    d=$(vmdir "$1")
    src=${2%/}
    dest=${3:-src/$(basename "$src")}
    [ -d "$src" ] || die "$src is not a directory"
    port=$(cat "$d/port")
    # shellcheck disable=SC2046
    ssh $(ssh_opts) -p "$port" clde@127.0.0.1 "mkdir -p '$dest'" || die "ssh failed"
    # build products and git metadata stay on the host; the guest builds
    # its own tree.  (.git is skipped: a worktree's .git is a file that
    # points at the host's repository.)
    rsync -a --delete -e "ssh $(ssh_opts) -p $port" \
        --exclude .git --exclude '*.o' --exclude '*.lo' --exclude '*.la' \
        --exclude .libs --exclude .deps --exclude autom4te.cache \
        "$src/" "clde@127.0.0.1:$dest/" || die "rsync failed"
    say "synced $src -> $1:$dest"
}

cmd_get() {
    [ $# -eq 3 ] || die "usage: vm.sh get NAME GUESTPATH HOSTPATH"
    d=$(vmdir "$1")
    # shellcheck disable=SC2046
    scp -q $(ssh_opts) -P "$(cat "$d/port")" "clde@127.0.0.1:$2" "$3"
}

# Debian packages that provide the shared libraries the ELF files under
# $1 need and that the tree does not ship itself.  Resolved with the
# host's dpkg, which is right when the host runs the guest's release
# (Debian 13); on other hosts this prints nothing and install says so.
host_deps() {
    command -v dpkg >/dev/null 2>&1 && command -v readelf >/dev/null 2>&1 || return 0
    find "$1" -type f \( -perm -u+x -o -name '*.so*' \) -size +1k 2>/dev/null |
    while IFS= read -r f; do
        [ "$(head -c 4 "$f" 2>/dev/null | od -An -c | tr -d ' ')" = '177ELF' ] || continue
        readelf -d "$f" 2>/dev/null | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p'
    done | sort -u | while IFS= read -r so; do
        [ -n "$(find "$1" -name "$so" 2>/dev/null | head -1)" ] && continue
        dpkg -S "*/$so" 2>/dev/null | sed 's/[:,].*//' | head -1
    done | sort -u
}

cmd_install() {
    [ $# -eq 2 ] || die "usage: vm.sh install NAME DESTDIR|TARBALL"
    d=$(vmdir "$1")
    [ -f "$d/port" ] || die "no VM $1"
    [ -n "$(vmpid "$1")" ] || die "$1 is not running (vm.sh start $1)"
    port=$(cat "$d/port")
    tree=$2 tmp=
    if [ -f "$tree" ]; then
        # unpack on the host too: the dependency scan reads the files
        tmp=$top/tmp/install.$$
        mkdir -p "$tmp" || die "cannot make $tmp"
        tar -C "$tmp" -xf "$tree" || { rm -rf "$tmp"; die "cannot unpack $tree"; }
        tree=$tmp
    fi
    [ -d "$tree" ] || die "$2 is neither a directory nor a tarball"
    [ -n "$(ls -A "$tree")" ] || { [ -n "$tmp" ] && rm -rf "$tmp"; die "$2 is empty"; }
    case $(ls -A "$tree" | tr '\n' ' ') in
        *usr*|*etc*|*opt*|*var*) ;;
        *) say "warning: $2 has no usr/, etc/, opt/ or var/ at its top; is it a DESTDIR root?" ;;
    esac
    deps=$(host_deps "$tree" | tr '\n' ' ' | sed 's/ $//')
    say "copying $2 into $1 ($(du -sh "$tree" | cut -f1))"
    # owned by root, modes masked by root's umask (022); setuid bits that
    # a non-root DESTDIR install could not set stay off (see SKILL.md)
    # shellcheck disable=SC2046
    tar -C "$tree" -cf - . | ssh $(ssh_opts) -p "$port" clde@127.0.0.1 \
        'sudo tar -C / --no-same-owner --no-same-permissions --no-overwrite-dir -xf -' ||
        { [ -n "$tmp" ] && rm -rf "$tmp"; die "copying into the guest failed"; }
    [ -n "$tmp" ] && rm -rf "$tmp"
    if [ -n "$deps" ]; then
        say "installing the packages it links against: $deps"
        # shellcheck disable=SC2046,SC2086
        ssh $(ssh_opts) -p "$port" clde@127.0.0.1 \
            "sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -q --no-install-recommends $deps >/tmp/clde-install-apt.log 2>&1" ||
            say "apt-get failed (vm.sh ssh $1 cat /tmp/clde-install-apt.log)"
    else
        say "no host dpkg/readelf: run ldd in the guest to find missing libraries"
    fi
    # shellcheck disable=SC2046
    ssh $(ssh_opts) -p "$port" clde@127.0.0.1 'sudo sh -s' <<'EOF' || die "post-install in the guest failed"
set -e
if [ -d /usr/dt/lib ] && ! grep -qs '^/usr/dt/lib$' /etc/ld.so.conf.d/*.conf; then
    echo /usr/dt/lib > /etc/ld.so.conf.d/clde.conf
fi
ldconfig
missing=$(for f in /usr/dt/bin/* /usr/dt/lib/*.so*; do
    [ -f "$f" ] && ldd "$f" 2>/dev/null | sed -n 's/^[[:space:]]*\([^ ]*\) => not found.*/\1/p'
done | sort -u | tr '\n' ' ')
[ -z "$missing" ] || echo "vm.sh: still unresolved in the guest: $missing" >&2
EOF
    # shellcheck disable=SC2046
    scp -q $(ssh_opts) -P "$port" "$(dirname "$0")/driver.sh" \
        clde@127.0.0.1:driver.sh || say "could not copy driver.sh"
    say "installed; e.g. vm.sh ssh $1 CLDE_BIN=/usr/dt/bin CLDE_DISPLAY=:1 sh driver.sh smoke"
}

cmd_swap() {
    [ $# -ge 1 ] && [ $# -le 2 ] || die "usage: vm.sh swap NAME [MIB]"
    d=$(vmdir "$1")
    [ -n "$(vmpid "$1")" ] || die "$1 is not running"
    n=${2:-1024}
    case $n in ''|*[!0-9]*|0) die "swap size must be MiB > 0" ;; esac
    # shellcheck disable=SC2046
    ssh $(ssh_opts) -p "$(cat "$d/port")" clde@127.0.0.1 "sudo sh -s $n" <<'EOF' || die "swap setup failed"
set -e
f=/swapfile n=$1
have=0; [ -f $f ] && have=$(( $(stat -c %s $f) / 1048576 ))
if [ "$have" -lt "$n" ]; then
    swapoff $f 2>/dev/null || true
    rm -f $f
    fallocate -l "${n}M" $f 2>/dev/null || dd if=/dev/zero of=$f bs=1M count="$n" status=none
    chmod 600 $f
    mkswap $f >/dev/null
fi
grep -q "^$f " /proc/swaps || swapon $f
grep -q "^$f " /etc/fstab || echo "$f none swap sw 0 0" >> /etc/fstab
free -m | sed -n '1p;3p'
EOF
}

cmd_stop() {
    [ $# -eq 1 ] || die "usage: vm.sh stop NAME"
    d=$(vmdir "$1")
    p=$(vmpid "$1")
    [ -n "$p" ] || { say "$1 is not running"; rm -f "$d/pid"; return 0; }
    # polite shutdown first, then SIGTERM to that one PID
    # shellcheck disable=SC2046
    ssh $(ssh_opts) -p "$(cat "$d/port")" clde@127.0.0.1 \
        'sudo systemctl poweroff' >/dev/null 2>&1
    i=0
    while kill -0 "$p" 2>/dev/null && [ $i -lt 30 ]; do sleep 1; i=$((i + 1)); done
    kill -0 "$p" 2>/dev/null && kill "$p"
    rm -f "$d/pid"
    say "stopped $1"
}

cmd_destroy() {
    [ $# -eq 1 ] || die "usage: vm.sh destroy NAME"
    d=$(vmdir "$1")
    [ -d "$d" ] || die "no VM $1"
    p=$(vmpid "$1")
    [ -n "$p" ] && kill "$p"
    rm -rf "$d"
    say "destroyed $1 (base image kept in $top/base)"
}

cmd_list() {
    for d in "$top"/vms/*/; do
        [ -d "$d" ] || continue
        n=$(basename "$d")
        st=stopped; [ -n "$(vmpid "$n")" ] && st="running pid $(vmpid "$n")"
        printf '%-20s %-22s ssh 127.0.0.1:%s  disk %s\n' "$n" "$st" \
            "$(cat "$d/port" 2>/dev/null)" "$(du -sh "$d/disk.qcow2" | cut -f1)"
    done
}

[ $# -ge 1 ] || { sed -n '2,/^set -u/p' "$0" | sed '$d; s/^# \{0,1\}//'; exit 2; }
c=$1; shift
case $c in
    create)  cmd_create "$@" ;;
    start)   cmd_start "$@" ;;
    ssh)     cmd_ssh "$@" ;;
    sync)    cmd_sync "$@" ;;
    get)     cmd_get "$@" ;;
    install) cmd_install "$@" ;;
    swap)    cmd_swap "$@" ;;
    stop)    cmd_stop "$@" ;;
    destroy) cmd_destroy "$@" ;;
    list)    cmd_list ;;
    *) die "unknown command $c" ;;
esac
