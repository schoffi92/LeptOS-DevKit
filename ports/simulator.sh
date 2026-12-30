# simulator.sh - what test/run_leptos_tests.sh of the ports that use port.sh
# shares: the pack's own programs with LeptOS's own C library, in the simulator
# on Linux or WSL (ports/vnc/test/leptrun.c). Sourced with HERE the port's
# folder (and SIM_DK the devkit's, if that is not HERE/../..); ../build.sh
# first.
#
#   $ROOT                /, as the programs see it: put files there
#   simulate < SCRIPT    runs LeptOS's sh on it; $R/NAME is a program of the
#                        pack. What came out is in $W/out
#   part NAME            of that: from the line "== NAME" to the next
#   check WHAT WANT GOT
#   finish
#
# The simulator has no fork(): a program that starts others does it here only
# with posix_spawn, and only LeptOS ones (the simulator's own commands are
# built for the PC): $ROOT/bin/lept-NAME is the pack's NAME, for that.
DK=${SIM_DK:-$(cd "${HERE:?}/../.." && pwd)}
[ -d "$HERE/build/bin" ] || { echo "run $HERE/build.sh first" >&2; exit 1; }
export LC_ALL=C.UTF-8           # lists sorted as LeptOS sorts them
W=$(mktemp -d)
trap 'rm -rf "${W:?}"' EXIT
good=0 bad=0
check() {
    if [ "$2" = "$3" ]; then good=$((good + 1)); echo "PASS $1"
    else bad=$((bad + 1)); echo "FAIL $1"; diff <(echo "$2") <(echo "$3") | head -20; fi
}
finish() { echo "$good checks passed, $bad failed"; [ $bad = 0 ]; exit; }

mkdir "$W/inc" "$W/lib" "$W/bin"
ln -s "$DK/include/rat" "$W/inc/rat"
gcc -O2 -w -fno-stack-protector -static-pie -I"$W/inc" -o "$W/leptrun" "$DK/ports/vnc/test/leptrun.c" || exit 1
cp "$HERE"/build/bin/* "$W/bin/"; chmod +x "$W"/bin/*
cp -L "$DK"/lib/libc.so* "$DK"/lib/libz.so* "$W/lib/"
[ -e "$W/lib/libz.so.1" ] || cp "$W/lib/libz.so" "$W/lib/libz.so.1"
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy LEPTOS_SIM_STATE=$W/sim
"$DK/bin/leptos-sim" --fresh -- true > /dev/null 2>&1
ROOT=$W/sim/root
: > "$ROOT/dev/null"             # the simulator has no devfs: an empty file will do
cp "$W/leptrun" "$ROOT/bin/"
for f in "$W"/bin/*; do cp "$f" "$ROOT/bin/lept-$(basename "$f")"; done
R="leptrun $W/lib $W/bin"
simulate() {
    { echo "R=\"$R\""; cat; } > "$ROOT/tmp/go.sh"
    timeout "${LIMIT:-100}" "$DK/bin/leptos-sim" -- sh /tmp/go.sh > "$W/out" 2>&1 || echo "(the simulator: $?)" >> "$W/out"
}
part() { awk -v n="== $1" '/^== /{on = $0 == n; next} on' "$W/out"; }
