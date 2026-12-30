# simulator.sh - what test/run_leptos_tests.sh of a port of a Rust program
# shares: the pack's own program with LeptOS's own C library, in the simulator
# on Linux or WSL (ports/vnc/test/leptrun.c). Sourced with HERE the port's
# folder and PROGRAM its name.
#
#   $ROOT                /, as the program sees it: put files there
#   simulate < SCRIPT    runs LeptOS's sh on it; $R is the program. What
#                        came out is in $W/out
#   part NAME            of that: from the line "== NAME" to the next
#   check NAME WANT GOT
#   finish
DK=$(cd "${HERE:?}/../.." && pwd)
P=$HERE/build/$PROGRAM
[ -f "$P" ] || { echo "run $HERE/build.sh first" >&2; exit 1; }
export LC_ALL=C.UTF-8           # lists sorted as LeptOS sorts them
W=$(mktemp -d)
trap 'rm -rf "${W:?}"' EXIT
good=0 bad=0
check() {
    if [ "$2" = "$3" ]; then good=$((good + 1)); echo "PASS $1"
    else bad=$((bad + 1)); echo "FAIL $1"; diff <(echo "$2") <(echo "$3") | head -20; fi
}
finish() { echo "$good checks passed, $bad failed"; [ $bad = 0 ]; exit; }

mkdir "$W/inc" "$W/lib"
ln -s "$DK/include/rat" "$W/inc/rat"
gcc -O2 -w -fno-stack-protector -static-pie -I"$W/inc" -o "$W/leptrun" "$DK/ports/vnc/test/leptrun.c" || exit 1
cp "$P" "$W/$PROGRAM"; chmod +x "$W/$PROGRAM"
cp -L "$DK"/lib/libc.so* "$W/lib/"
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy LEPTOS_SIM_STATE=$W/sim
"$DK/bin/leptos-sim" --fresh -- true > /dev/null 2>&1
ROOT=$W/sim/root
: > "$ROOT/dev/null"             # the simulator has no devfs: an empty file will do
cp "$W/leptrun" "$ROOT/bin/"
cp "$W/$PROGRAM" "$ROOT/bin/lept-$PROGRAM"     # for it to start: the simulator's own
                                             # programs are built for the PC
simulate() {
    { echo "R=\"leptrun $W/lib $W/$PROGRAM\""; cat; } > "$ROOT/tmp/go.sh"
    timeout 55 "$DK/bin/leptos-sim" -- sh /tmp/go.sh > "$W/out" 2>&1
}
part() { awk -v n="== $1" '/^== /{on = $0 == n; next} on' "$W/out"; }
