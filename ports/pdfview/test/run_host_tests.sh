#!/bin/sh
# run_host_tests.sh - pdfview, the LeptOS program of the pack, tried on Linux
# or WSL in the devkit's simulator (about a minute; ../../vnc/test says how).
#
#   draw    the engine, built for LeptOS and for this machine: the same
#           pictures, text, links and contents, from good files and bad ones
#   drawbad, drawlong   the same with damaged files, and 3000 pages
#   drawmore            and with any PDF files you put into WORK/pdf
#   the others (test_view.py) use the window: they type, click and look
#           through ports/vnc's server
#
#   ./run_host_tests.sh            needs ../build.sh and ../../vnc/build.sh run
#   ./run_host_tests.sh find       only these parts
#
# Uses ports 5941-5951 on 127.0.0.1, and WORK (~/.cache/leptos-pdfview-tests).
set -e
MINE=$(cd "$(dirname "$0")" && pwd)
VNC=$MINE/../../vnc
WORK=${WORK:-$HOME/.cache/leptos-pdfview-tests}
[ -f "$MINE/../build/bin/pdfview" ] || { echo "run_host_tests.sh: run ../build.sh first" >&2; exit 1; }
[ -f "$VNC/build/vncd.stripped" ] || { echo "run_host_tests.sh: run ../../vnc/build.sh first" >&2; exit 1; }
set -- "${@:-all}"
PARTS=$*
set -- "$VNC/test/lib.sh"
# (lib.sh looks beside the script that sources it)
eval "$(sed "s|^HERE=.*|HERE=$(cd "$VNC/test" && pwd)|" "$1")"

export DK WORK BIN="$WORK/bin" PYTHONDONTWRITEBYTECODE=1 PYTHONPATH="$VNC/test" PDF="$WORK/pdf"
mkdir -p "$BIN"
cp "$VNC/build/vncd.stripped" "$BIN/vncd"
cp "$VNC/build/vncpasswd.stripped" "$BIN/vncpasswd"
cp "$MINE/../build/bin/pdfview" "$MINE/../build/test/drawtest" "$BIN/"
cp "$MINE/../build/test/drawtest-pc" "$WORK/"
"$DK/bin/leptos-cc" -O2 -Wall -Wno-unused-parameter -o "$BIN/desk" "$VNC/test/desk.c" "$VNC/sys.c" -lgfx
python3 -I "$MINE/mkpdf.py" "$PDF"
sim_setup

n=5940 failed=0
[ "$PARTS" != all ] || PARTS="draw drawbad drawlong drawmore read find select links locked trouble places"
for t in $PARTS; do
    n=$((n + 1))
    (timeout 110 python3 "$MINE/test_view.py" "$t" $n > "$WORK/$t.out" 2>&1 || echo "FAIL: part $t" >> "$WORK/$t.out") &
done
wait
for t in $PARTS; do
    echo "---- $t"
    cat "$WORK/$t.out"
    ! grep -q '^FAIL' "$WORK/$t.out" || failed=$((failed + 1))
done
echo
if [ $failed = 0 ]; then echo "all parts pass"; else echo "$failed parts FAILED"; exit 1; fi
