# lib.sh - for the scripts here: the simulator, and LeptOS programs in it.
# WORK holds everything they make.
HERE=$(cd "$(dirname "$0")" && pwd)
PORT=$(cd "$HERE/.." && pwd)
DK=$(cd "$PORT/../.." && pwd)
WORK=${WORK:-$HOME/.cache/leptos-vnc-tests}
mkdir -p "$WORK/inc"
ln -sfn "$DK/include/rat" "$WORK/inc/rat"
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy LEPTOS_SIM_STATE="$WORK/sim"

# The simulated machine, and leptrun in it.
sim_setup() {
    gcc -O2 -g -Wall -Wno-unused-parameter -fno-stack-protector -static-pie \
        -I"$WORK/inc" -o "$WORK/leptrun" "$HERE/leptrun.c"
    "$DK/bin/leptos-sim" "$@" -- true >/dev/null 2>&1       # makes its disk
    cp "$WORK/leptrun" "$WORK/sim/root/bin/leptrun"
}
sim() { "$DK/bin/leptos-sim" "$@"; }
