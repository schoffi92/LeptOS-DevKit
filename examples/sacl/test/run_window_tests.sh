#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# run_window_tests.sh - the window, LeptOS's own program, on Linux or WSL in
# the devkit's simulator: test_window.py clicks, types and looks through
# its ports/vnc's server. Needs ../build.sh and the devkit's
# ports/vnc/build.sh run.
#
#   ./run_window_tests.sh [PART...]
#
# Uses ports 5961-5975 on 127.0.0.1, and WORK (~/.cache/leptos-sacl-tests).
set -e
MINE=$(cd "$(dirname "$0")" && pwd)
HERE=$(cd "$MINE/.." && pwd)
. "$HERE/tools/devkit.sh"
VNC=$DK/ports/vnc
WORK=${WORK:-$HOME/.cache/leptos-sacl-tests}
[ -f "$MINE/../build/test/sacl" ] || { echo "run ../build.sh first" >&2; exit 1; }
[ -f "$VNC/build/vncd.stripped" ] || { echo "run ports/vnc/build.sh first" >&2; exit 1; }
PARTS=${*:-look turn boards sound cables keys looper broken install forward crash killed output card midi}
eval "$(sed "s|^HERE=.*|HERE=$(cd "$VNC/test" && pwd)|" "$VNC/test/lib.sh")"
export DK WORK BIN="$WORK/bin" SACL="$MINE/.." PYTHONDONTWRITEBYTECODE=1 PYTHONPATH="$VNC/test"
mkdir -p "$BIN"
cp "$VNC/build/vncd.stripped" "$BIN/vncd"
cp "$VNC/build/vncpasswd.stripped" "$BIN/vncpasswd"
PROGRAMS=${PROGRAMS:-$MINE/../build/test}
cp "$PROGRAMS/sacl" "$PROGRAMS/sacl-cell" "$BIN/"
# LeptOS's libraries and, as sacl-cell was linked with them, the effects.
mkdir -p "$WORK/lib"
cp -L "$DK"/lib/*.so "$MINE"/../build/leptos-x86_64/*.so "$WORK/lib/"
"$DK/bin/leptos-cc" -O2 -Wall -Wno-unused-parameter -o "$BIN/desk" "$VNC/test/desk.c" "$VNC/sys.c" -lgfx
"$DK/bin/leptos-cc" -O2 -Wall -o "$BIN/dialogs" "$MINE/dialogs.c"
"$DK/bin/leptos-cc" -O2 -Wall -o "$BIN/ear" "$MINE/ear.c" -lsound -lgfx -lm
"$DK/bin/leptos-cc" -O2 -Wall -o "$BIN/keys" "$MINE/keys.c"
sim_setup
for f in filedlg msgbox inputbox; do cp "$BIN/dialogs" "$WORK/sim/root/bin/$f"; done
n=5960 failed=0 beside=
for t in $PARTS; do
    n=$((n + 1))
    (timeout 100 python3 "$MINE/test_window.py" "$t" $n > "$WORK/$t.out" 2>&1 || echo "FAIL: part $t" >> "$WORK/$t.out") &
    beside="$beside $!"
    # Six at a time: each is a whole LeptOS, and has to keep up.
    set -- $beside
    if [ $# = 6 ]; then wait "$1"; shift; beside=$*; fi
done
wait
for t in $PARTS; do
    echo "---- $t"
    cat "$WORK/$t.out"
    ! grep -q '^FAIL' "$WORK/$t.out" || failed=$((failed + 1))
done
if [ $failed = 0 ]; then echo "all parts pass"; else echo "$failed parts FAILED"; exit 1; fi
