# Testing with VMs

`tools/vm/` builds and drives test VMs **without root** (QEMU + KVM,
user-mode networking). The full reference is
[tools/vm/README.md](https://github.com/astartes-gaming/clanker-desktop-environment/blob/master/tools/vm/README.md).

## Debian 13, the usual way

```sh
cd cde && ./autogen.sh && ./configure && make -j"$(nproc)" && cd ..
tools/vm/build-vm.sh                    # base image, payload, overlay disk
tools/vm/vmctl.py boot --ram 2048 --cpus 2
tools/vm/vmctl.py provision             # Xorg, CDE runtime, CDE
```

Then log in as `tester` at the dtlogin screen (the passwords are in
`tools/vm/out/credentials`) and run the self-test:

```sh
tools/vm/vmctl.py run "sh /root/payload/selftest.sh PASSWORD" -t 900
```

Build the payload on the same Debian release the VM runs (a newer
host glibc makes binaries the VM cannot load). A `distrobox` or
container with `debian:13` works.

## Seeing the VM

```sh
tools/vm/vmctl.py boot --window     # QEMU in a GTK window
tools/vm/vmctl.py screenshot shot.png
tools/vm/vmctl.py type 'text'; tools/vm/vmctl.py key ret
```

## Many VMs from one base

Each extra VM is a qcow2 overlay on the provisioned base, so it stores
only its own changes:

```sh
mkdir -p ~/clanker-tests/vm1
qemu-img create -f qcow2 -b "$PWD/tools/vm/out/disk.qcow2" -F qcow2 \
    ~/clanker-tests/vm1/disk.qcow2 32G
ln -s "$PWD/tools/vm/out/payload.tar" "$PWD/tools/vm/out/credentials" ~/clanker-tests/vm1/
VM_OUT=~/clanker-tests/vm1 tools/vm/vmctl.py boot --ram 2048
```

Don't boot the base itself while overlays on it exist. Keep all
temporary VMs in one folder so `rm -rf ~/clanker-tests` removes them.

## Other distributions

Fedora, Arch, openSUSE and Gentoo were tested from their official cloud
images, configured by cloud-init from a small local web server:

```sh
qemu-system-x86_64 ... \
  -smbios type=1,serial=ds=nocloud\;s=http://10.0.2.2:8765/fedora/
```

The server (bound to 127.0.0.1) serves `user-data` (root password,
growing the disk) and `meta-data`. `vmctl.py run` recognises these
images' shell prompts. Gentoo's image boots only with UEFI (OVMF), and
its kernel has no DRM driver for QEMU's display.

The dependency lists used for each distribution are on
[[Installing on your distribution]]; the results are on
[[Compatibility]].
