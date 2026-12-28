#!/bin/sh
# run_host_tests.sh - the packs' own LeptOS programs, tried on Linux or WSL
# in the devkit's simulator (under two minutes).
#
# The simulator runs Lua apps only. leptrun.c adds what is missing: it loads
# a LeptOS program with the devkit's libraries, passes its kernel calls on
# to the simulator (its display server, inputd, clipd are LeptOS's own), and
# stands in for netd with this machine's sockets. So the programs are
# those of the packs, but the kernel, the network and the drivers are not
# LeptOS's.
#
#   ./run_host_tests.sh              needs ../build.sh run first
#   ./run_host_tests.sh use keys     only these parts
#
# The parts ssh* also need OpenSSH's server (sshd, run as you on a port of its
# own) and ../../dropbear/build.sh run: they are skipped without.
#
# Uses ports 5951-5986 on 127.0.0.1, and WORK (~/.cache/leptos-vnc-tests).
set -e
. "$(dirname "$0")/lib.sh"
[ -f "$PORT/build/vncview.stripped" ] || { echo "run_host_tests.sh: run ../build.sh first" >&2; exit 1; }

export DK WORK BIN="$WORK/bin" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$BIN"
for p in vncd vncpasswd vncview; do cp "$PORT/build/$p.stripped" "$BIN/$p"; done
"$DK/bin/leptos-cc" -O2 -Wall -Wno-unused-parameter -o "$BIN/desk" "$HERE/desk.c" "$PORT/sys.c" -lgfx
sim_setup

n=5950 failed=0
batch() {                               # parts side by side
    for t in "$@"; do
        n=$((n + 1))
        case $t in
        basics|keys|pointer|clipboard|crowd|prompt) s=test_server.py;;
        *) s=test_viewer.py;;
        esac
        (timeout 120 python3 "$HERE/$s" "$t" $n > "$WORK/$t.out" 2>&1 || echo "FAIL: part $t" >> "$WORK/$t.out") &
    done
    wait
    for t in "$@"; do
        echo "---- $t"
        cat "$WORK/$t.out"
        ! grep -q '^FAIL' "$WORK/$t.out" || failed=$((failed + 1))
    done
}
if [ $# -gt 0 ]; then batch "$@"; else
    batch basics keys pointer clipboard crowd prompt
    batch use encodings scaled layouts watch bad errors
    batch ssh sshbad sshgone
fi
echo
if [ $failed = 0 ]; then echo "all parts pass"; else echo "$failed parts FAILED"; exit 1; fi
