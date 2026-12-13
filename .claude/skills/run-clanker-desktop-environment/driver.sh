#!/bin/sh
# driver.sh - build, launch and drive CLDE (the cde/ tree) on a private,
# headless X display.  Run from the repository root.
#
#   driver.sh build                 autogen/configure (first time) + make
#   driver.sh start                 private Xvfb + session bus + throwaway home
#   driver.sh wm                    start dtwm and wait until it manages
#   driver.sh run NAME [ARGS...]    start a CLDE program (prints its pid)
#   driver.sh wait CLASS [SECS]     wait for a visible window of WM_CLASS
#   driver.sh windows               list visible windows: id class "title" geometry
#   driver.sh ss FILE.png [PCT]     screenshot of the whole display
#   driver.sh click X Y | key KEYS | type TEXT
#   driver.sh mem PID               PSS/RSS of a process (kB)
#   driver.sh smoke                 dtwm + 8 apps; report window/running per app
#   driver.sh stop                  stop everything started here, and Xvfb
#
# Environment:
#   CLDE_BIN     run binaries from here (e.g. /usr/dt/bin, the installed
#                build) instead of the build tree in cde/
#   CLDE_RUNNER  prefix for every program, e.g. "qemu-x86_64 -cpu Conroe-v1"
#   CLDE_DISPLAY X display to create (default :57)
#   CLDE_SIZE    Xvfb screen (default 1280x800x24)
#   CLDE_LANG    locale for the programs (default C; dtterm garbles its
#                output under UTF-8 locales in a fresh home)
#   CLDE_RUN     state directory (default ${TMPDIR:-/tmp}/clde-run-$(id -u))
#
# Programs never see your real session: env -i, HOME is a throwaway
# directory, DISPLAY is the private Xvfb, the session bus is private, and
# PATH is a copy without pkexec/sudo/su/systemctl/loginctl/busctl/reboot/
# poweroff/halt/shutdown/xdg-open.  "stop" only signals processes whose
# environment has that throwaway HOME.
set -u
top=$(cd "$(dirname "$0")/../../.." && pwd)        # repository root
tree=$top/cde
disp=${CLDE_DISPLAY:-:57}
run=${CLDE_RUN:-${TMPDIR:-/tmp}/clde-run-$(id -u)}
home=$run/home
logs=$run/logs

die() { echo "driver: $*" >&2; exit 1; }

env_file() { cat "$run/env" 2>/dev/null; }

# the environment every program gets
penv() {
    libs=
    [ -z "${CLDE_BIN:-}" ] && libs=$(find "$tree/lib" -type d -name .libs | tr '\n' ':')
    echo "HOME=$home USER=$(id -un) LOGNAME=$(id -un) DISPLAY=$disp" \
         "LANG=${CLDE_LANG:-C} PATH=${CLDE_BIN:-/usr/dt/bin}:$run/pbin" \
         "$(env_file) ${libs:+LD_LIBRARY_PATH=$libs}"
}

binary() {
    if [ -n "${CLDE_BIN:-}" ]; then
        [ -x "$CLDE_BIN/$1" ] && { echo "$CLDE_BIN/$1"; return; }
        die "no $1 in $CLDE_BIN"
    fi
    # libtool puts the real binary in .libs/ and a wrapper script beside it
    b=$(find "$tree/programs" -path "*/.libs/$1" -type f -perm -u+x 2>/dev/null | head -1)
    [ -n "$b" ] || b=$(find "$tree/programs" -name "$1" -type f -perm -u+x \
                        ! -name '*.sh' 2>/dev/null | head -1)
    [ -n "$b" ] || die "no built $1 under cde/programs (driver.sh build?)"
    echo "$b"
}

x() { DISPLAY=$disp "$@"; }

cmd_build() {
    cd "$tree" || exit 1
    [ -x configure ] || ./autogen.sh || exit 1
    [ -f Makefile ] || ./configure || exit 1
    make -j"$(nproc)"
}

cmd_start() {
    mkdir -p "$home" "$logs" "$run/pbin"
    if [ ! -e "$run/pbin/sh" ]; then
        for d in /usr/local/bin /usr/bin /bin /usr/sbin /sbin; do
            for f in "$d"/*; do
                n=${f##*/}
                case $n in pkexec|sudo|su|systemctl|loginctl|busctl|reboot|poweroff|halt|shutdown|xdg-open) continue ;; esac
                [ -e "$run/pbin/$n" ] || ln -s "$f" "$run/pbin/$n"
            done
        done
    fi
    if ! x xdpyinfo >/dev/null 2>&1; then
        Xvfb "$disp" -noreset -nolisten tcp -screen 0 "${CLDE_SIZE:-1280x800x24}" \
            > "$logs/Xvfb.log" 2>&1 &
        echo $! > "$run/xvfb.pid"
        i=0; until x xdpyinfo >/dev/null 2>&1; do
            i=$((i+1)); [ $i -gt 100 ] && die "Xvfb $disp did not start ($logs/Xvfb.log)"
            sleep 0.1
        done
    fi
    if [ ! -s "$run/env" ]; then
        a=$(env -i HOME="$home" PATH=/usr/bin:/bin dbus-daemon --session --fork \
            --print-address 2>/dev/null)
        [ -n "$a" ] && echo "DBUS_SESSION_BUS_ADDRESS=$a" > "$run/env"
    fi
    echo "display $disp ready; home $home; logs $logs"
}

cmd_run() {
    [ $# -ge 1 ] || die "run NAME [ARGS...]"
    x xdpyinfo >/dev/null 2>&1 || die "no display: driver.sh start"
    name=$1; shift
    b=$(binary "$name") || exit 1
    # shellcheck disable=SC2046  # penv is a word list
    env -i $(penv) ${CLDE_RUNNER:-} "$b" "$@" > "$logs/$name.log" 2>&1 &
    echo $!
}

cmd_wm() {
    x xprop -root -remove _MOTIF_WM_INFO 2>/dev/null
    pid=$(cmd_run dtwm "$@") || exit 1
    i=0; until x xprop -root _MOTIF_WM_INFO 2>/dev/null | grep -q '^_MOTIF_WM_INFO('; do
        i=$((i+1)); [ $i -gt 600 ] && die "dtwm did not start ($logs/dtwm.log)"
        kill -0 "$pid" 2>/dev/null || die "dtwm exited ($logs/dtwm.log)"
        sleep 0.1
    done
    echo "$pid"
}

cmd_wait() {
    [ $# -ge 1 ] || die "wait CLASS [SECS]"
    _wmax=$(( ${2:-30} * 10 )); _wi=0      # (sh has no locals: own names)
    until x xdotool search --onlyvisible --class "^$1\$" >/dev/null 2>&1; do
        _wi=$((_wi+1)); [ $_wi -gt $_wmax ] && { echo "no $1 window" >&2; return 1; }
        sleep 0.1
    done
    x xdotool search --onlyvisible --class "^$1\$" | head -1
}

cmd_windows() {
    for w in $(x xdotool search --onlyvisible --name . 2>/dev/null); do
        c=$(x xprop -id "$w" WM_CLASS 2>/dev/null | sed -n 's/.*= "[^"]*", "\(.*\)"/\1/p')
        [ -n "$c" ] || continue
        t=$(x xdotool getwindowname "$w" 2>/dev/null)
        g=$(x xdotool getwindowgeometry "$w" 2>/dev/null | awk '/Position/{p=$2} /Geometry/{print $2"+"p}')
        printf '%s %s "%s" %s\n' "$w" "$c" "$t" "$g"
    done
}

cmd_ss() {
    [ $# -ge 1 ] || die "ss FILE.png [PERCENT]"
    x xwd -root -silent | convert xwd:- -resize "${2:-100}%" "$1" && echo "$1"
}

cmd_mem() {
    awk '/^Pss:/{p=$2} /^Rss:/{r=$2} END{printf "PSS %d kB  RSS %d kB\n", p, r}' \
        "/proc/$1/smaps_rollup"
}

cmd_smoke() {
    cmd_start >/dev/null
    wm=$(cmd_wm) || exit 1
    echo "dtwm       pid $wm"
    set -- dtterm:Dtterm: dtpad:Dtpad:-standAlone dtfile:Dtfile:-folder@$home \
           dtcalc:Dtcalc: dtstyle:Dtstyle: dticon:Dticon: dtcm:Dtcm: \
           dthelpview:Dthelpview:-helpVolume@Intromgr
    for spec; do
        n=${spec%%:*}; r=${spec#*:}; c=${r%%:*}; a=$(echo "${r#*:}" | tr @ ' ')
        # shellcheck disable=SC2086
        p=$(cmd_run "$n" $a) || continue
        echo "$n $c $p" >> "$run/smoke.$$"
    done
    fail=0
    while read -r n c p; do
        w=no; cmd_wait "$c" "${SMOKE_WAIT:-40}" >/dev/null 2>&1 && w=yes
        a=no; kill -0 "$p" 2>/dev/null && a=yes
        [ $w$a = yesyes ] || fail=1
        printf '%-10s window %-3s running %-3s %s\n' "$n" "$w" "$a" "$(cmd_mem "$p" 2>/dev/null)"
    done < "$run/smoke.$$"
    rm -f "$run/smoke.$$"
    cmd_ss "$run/smoke.png" 60 >/dev/null && echo "screenshot $run/smoke.png"
    return $fail
}

cmd_stop() {
    n=0
    for d in /proc/[0-9]*; do
        [ -O "$d" ] || continue
        if { tr '\0' '\n' < "$d/environ"; } 2>/dev/null | grep -qx "HOME=$home"; then
            kill "${d#/proc/}" 2>/dev/null && n=$((n+1))
        fi
    done
    rm -f "$run/env"
    if [ -s "$run/xvfb.pid" ]; then
        p=$(cat "$run/xvfb.pid")
        tr '\0' ' ' < "/proc/$p/cmdline" 2>/dev/null | grep -q "^Xvfb $disp " && kill "$p"
        rm -f "$run/xvfb.pid"
    fi
    echo "stopped $n programs and the display"
}

c=${1:-}; [ $# -gt 0 ] && shift
case $c in
build|start|wm|run|wait|windows|ss|mem|smoke|stop) "cmd_$c" "$@" ;;
click) x xdotool mousemove "$1" "$2" click 1 ;;
key)   x xdotool key "$@" ;;
type)  x xdotool type -- "$*" ;;
*) sed -n '2,/^set -u/p' "$0" | sed '$d; s/^# \{0,1\}//'; exit 2 ;;
esac
