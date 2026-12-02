#!/bin/sh
# Show the test VM in a window, booting it if needed (for a desktop
# shortcut).  VM_RAM / VM_CPUS / VM_OUT as for vmctl.py.
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${VM_OUT:-$HERE/out}

say() {
	echo "$1" >&2
	command -v notify-send >/dev/null && notify-send "Clanker test VM" "$1"
}

if [ ! -f "$OUT/disk.qcow2" ]; then
	say "No VM yet: build it with tools/vm/build-vm.sh"
	exit 1
fi
if [ -f "$OUT/qemu.pid" ] && kill -0 "$(cat "$OUT/qemu.pid")" 2>/dev/null; then
	# A headless VM has no window to show; offer to restart it with one.
	say "The VM is already running headless. Stop it with 'tools/vm/vmctl.py stop', then open this shortcut again."
	exit 1
fi
exec "$HERE/vmctl.py" boot --ram "${VM_RAM:-1024}" --cpus "${VM_CPUS:-2}" --window
