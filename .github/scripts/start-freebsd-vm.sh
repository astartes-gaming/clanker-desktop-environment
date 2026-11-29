#!/usr/bin/env bash
# Boot FreeBSD's release image with a per-job SSH key on the loopback interface.
set -euo pipefail

job=$RUNNER_TEMP/freebsd-ci
vm=$job/vm
logs=$job/diagnostics
mkdir -p "$vm/seed" "$logs"
cd "$vm"

image=FreeBSD-15.1-RELEASE-amd64-BASIC-CLOUDINIT-ufs.qcow2
url=https://download.freebsd.org/releases/VM-IMAGES/15.1-RELEASE/amd64/Latest
if [[ ! -f $image.xz ]]; then
    curl --fail --verbose --show-error --location --retry 3 --connect-timeout 20 \
        --max-time 900 "$url/$image.xz" -o "$image.xz"
fi
# FreeBSD's CHECKSUM.SHA256 for the compressed 15.1-RELEASE amd64 image.
printf '%s  %s\n' e4ca4db889f8559c9b9dfcacc70405c038476f4b6d41649b152d3809a2ed9e1f \
    "$image.xz" | sha256sum --check
xz --decompress "$image.xz"
qemu-img resize -q "$image" 20G

ssh-keygen -q -t ed25519 -N '' -C cde-freebsd-ci -f key
printf 'instance-id: cde-freebsd-ci\nlocal-hostname: cde-freebsd\n' > seed/meta-data
# nuageinit reads these files before sshd starts. Keep the guest at the
# release under test instead of rebooting into a first-boot pkgbase update.
cat > seed/user-data <<EOF
#cloud-config
users:
  - name: root
    ssh_authorized_keys:
      - "$(cat key.pub)"
write_files:
  - path: /etc/rc.conf.d/firstboot_pkg_upgrade
    content: 'firstboot_pkg_upgrade_enable="NO"'
  - path: /etc/rc.conf.d/sshd
    content: 'sshd_flags="-o PermitRootLogin=prohibit-password -o PasswordAuthentication=no"'
EOF
xorriso -as mkisofs -quiet -V cidata -J -R -o seed.iso seed

accel=(-accel tcg -cpu max)
if [[ -c /dev/kvm ]]; then
    if [[ ! -w /dev/kvm ]]; then sudo setfacl -m "u:$(id -un):rw" /dev/kvm; fi
    accel=(-accel kvm -cpu host)
fi
qemu-system-x86_64 "${accel[@]}" -smp 2 -m 4096 \
    -drive "file=$image,if=virtio,format=qcow2,discard=unmap" -cdrom seed.iso -boot order=c \
    -nic user,model=virtio-net-pci,ipv6=off,hostfwd=tcp:127.0.0.1:2225-:22 \
    -display none -monitor none -serial "file:$logs/console.log" \
    -daemonize -pidfile "$vm/qemu.pid"

cat > "$job/ssh_config" <<EOF
Host freebsd
    HostName 127.0.0.1
    Port 2225
    User root
    IdentityFile "$vm/key"
    IdentitiesOnly yes
    BatchMode yes
    ConnectTimeout 5
    StrictHostKeyChecking accept-new
    UserKnownHostsFile "$vm/known_hosts"
    ServerAliveInterval 15
    ServerAliveCountMax 4
EOF
deadline=$((SECONDS + 600))
until ssh -F "$job/ssh_config" freebsd true 2>"$logs/ssh.log"; do
    if (( SECONDS >= deadline )) || ! kill -0 "$(<qemu.pid)" 2>/dev/null; then
        cat "$logs/ssh.log" >&2
        tail -80 "$logs/console.log" >&2
        exit 1
    fi
    sleep 5
done
ssh -F "$job/ssh_config" freebsd 'uname -a; df -h /'
