#!/bin/sh
#
# install-init.sh - install (or remove) the service definitions of one
# init system: dtlogin, rpc.cmsd (dtcmsd) and rpc.ttdbserver
# (ttdbserverd).  Run by "make install" (configure --with-init).
#
#   install-init.sh install|uninstall INIT RCDIR DIR
#
#   INIT   systemd sysv openrc runit s6 dinit freebsd netbsd openbsd smf
#   RCDIR  contrib/rc in the build tree (the files configure made)
#   DIR    where the files go on the target system; $DESTDIR is put
#          in front of it when set
#
# Only copies files: it never enables or starts a service.  Each
# directory gets the README that says how to.
#
# Part of the Clanker Desktop Environment (LGPL-2.0-or-later).

set -e

action=$1 init=$2 rcdir=$3 dir=$4
if [ $# -ne 4 ]; then
	echo "usage: $0 install|uninstall INIT RCDIR DIR" >&2
	exit 2
fi
srcdir=${SRCDIR:-$rcdir}
dest="$DESTDIR$dir"

# put SRC (a file configure made, or a source file) at DEST, MODE
put() {
	_src=$rcdir/$1
	[ -f "$_src" ] || _src=$srcdir/$1
	case $action in
	install)
		mkdir -p "$dest/`dirname "$2"`"
		# @CDE_INIT_DIR@: where these files are on the target system
		sed "s|@CDE_INIT_DIR@|$dir|g" "$_src" > "$dest/$2.tmp"
		chmod "$3" "$dest/$2.tmp"
		mv -f "$dest/$2.tmp" "$dest/$2"
		;;
	uninstall)
		rm -f "$dest/$2"
		;;
	esac
}

# an empty file (s6-rc dependencies.d entries)
touchf() {
	case $action in
	install) mkdir -p "$dest/`dirname "$1"`"; : > "$dest/$1"; chmod 644 "$dest/$1" ;;
	uninstall) rm -f "$dest/$1" ;;
	esac
}

# one line of text in a file (s6-rc "type")
line() {
	case $action in
	install) mkdir -p "$dest/`dirname "$1"`"; echo "$2" > "$dest/$1"; chmod 644 "$dest/$1" ;;
	uninstall) rm -f "$dest/$1" ;;
	esac
}

services="dtlogin dtcmsd ttdbserverd"

case $init in
systemd)
	for s in $services; do put systemd/$s.service $s.service 644; done
	put systemd/README README 644 ;;
sysv|openrc)
	for s in $services; do put $init/$s $s 755; done
	put $init/README README 644 ;;
dinit)
	for s in $services; do put dinit/$s $s 644; done
	put dinit/README README 644 ;;
runit)
	for s in $services; do put runit/$s.run $s/run 755; done
	put runit/README README 644 ;;
s6)
	for s in $services; do
		put s6/$s.run $s/run 755
		line $s/type longrun
		touchf $s/dependencies.d/rpcbind
	done
	put s6/README README 644 ;;
freebsd|netbsd)
	for s in $services; do put $init/$s $s 755; done
	put $init/README README 644 ;;
openbsd)
	# OpenBSD's calendar server script has always been called cmsd
	for s in dtlogin cmsd ttdbserverd; do put openbsd/$s $s 755; done
	put openbsd/README README 644 ;;
smf)
	for s in $services; do
		put smf/$s.xml $s.xml 644
		put smf/svc-$s svc-$s 755
	done
	put smf/README README 644 ;;
*)
	echo "$0: unknown init system \"$init\"" >&2
	exit 2 ;;
esac

if [ "$action" = uninstall ]; then
	# remove the directories left empty, deepest first
	for s in $services cmsd; do
		rmdir "$dest/$s/dependencies.d" 2>/dev/null || :
		rmdir "$dest/$s" 2>/dev/null || :
	done
	rmdir "$dest" 2>/dev/null || :
fi
exit 0
