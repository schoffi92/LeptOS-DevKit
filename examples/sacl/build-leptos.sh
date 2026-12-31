#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# build-leptos.sh - SACL built on LeptOS itself, with its own compiler
# TinyCC: sacl.lapp, and in build/bin the tools
# boardrun and fxrun. build.sh is for Linux and FreeBSD.
#
#   sh build-leptos.sh          sacl.lapp, signed with $PACK_KEY (default
#                               ~/.config/leptos/pack.key) if that exists
#   sh build-leptos.sh test     and tests: the pedals, the engine, pedals in
#                               processes of their own that crash and get stuck.
#                               Nothing is to be heard
#
# TinyCC does not optimize: these pedals take longer than those that build.sh
# makes for LeptOS (README.md). The sound is the same.
#
# (test/run_tinycc_tests.sh runs this in the simulator, where RUN starts a
# LeptOS program, and effects are LINKED to what opens them.)
set -e
[ -f tools/sources.sh ] || { echo "build-leptos.sh: run it in SACL's folder" >&2; exit 1; }
. tools/sources.sh
if [ ! -f /usr/include/lsound.h ] || [ ! -f /lib/libsound.so ]; then
    echo "build-leptos.sh: this LeptOS is too old for SACL (no libsound): it needs one from 30 December 2026 on" >&2
    exit 1
fi
# TinyCC does not say these by itself, and <time.h> wants them.
FLAGS="-std=gnu11 -O2 -D_POSIX_TIMERS=200809L -D_POSIX_MONOTONIC_CLOCK=200809L -Iinclude -Isrc -Iapp"
L=build/leptos-x86_64
O=build/leptos-objects
mkdir -p $L build/bin

# tcc itself, not leptos-cc: that reads all of LeptOS's libraries for each link,
# to find the needed ones. Here they are named. (The C library has libm's.)
# A command on LeptOS holds 64 words: so every source by itself, four at a time.
JOBS= N=0
finish() {
    for J in $JOBS; do wait $J || { echo "build-leptos.sh: that did not compile" >&2; exit 1; }; done
    JOBS= N=0
}
compile() {
    for F in "$@"; do
        mkdir -p $O/${F%/*}
        tcc $FLAGS -c -o $O/${F%.c}.o $F &
        JOBS="$JOBS $!" N=$((N + 1))
        [ $N -lt 4 ] || finish
    done
    finish
}
objects() { for F in "$@"; do echo $O/${F%.c}.o; done; }
program() {     # program NAME OBJECT... -lLIBRARY..., each that it uses
    NAME=$1; shift
    tcc -o $O/program "$@"
    strip -o $NAME $O/program
}

echo "The programs"
compile $APP tools/cell.c tools/midi.c tools/boardrun.c tools/fxrun.c tools/packpedal.c
program build/bin/sacl $(objects $APP) -lmgf -lsound -lgfx -limage -lz
program build/bin/sacl-cell $(objects $CELL)
program build/bin/sacl-midi $(objects $MIDI)
program build/bin/boardrun $(objects tools/boardrun.c $ENGINE $OUT) -lgfx -lz
program build/bin/fxrun $(objects $FXRUN $OUT) -lgfx
program build/bin/packpedal $(objects tools/packpedal.c $ENGINE) -lz

echo "The pedals"
for P in pedals/*; do
    ID=$(id $P)
    tcc $FLAGS -shared -Wl,-soname=$ID.so -o $L/$ID.so $P/$ID.c
    $RUN build/bin/packpedal $P LICENSE leptos-x86_64=$L/$ID.so
done

WHAT=$1
set -- bin/sacl=build/bin/sacl bin/sacl-cell=build/bin/sacl-cell bin/sacl-midi=build/bin/sacl-midi share/doc/sacl/LICENSE=LICENSE share/doc/sacl/LICENSE.LGPL=LICENSE.LGPL
for F in boards/*.saclboard; do set -- "$@" share/sacl/$F=$F; done
for F in pedals/*/*.saclpedal; do set -- "$@" share/sacl/pedals/${F##*/}=$F; done
[ -n "$PACK_KEY" ] || PACK_KEY=$HOME/.config/leptos/pack.key
[ -f "$PACK_KEY" ] || PACK_KEY=
export PACK_KEY
mkpack sacl.lapp app/manifest.json "$@"
if [ -n "$PACK_KEY" ]; then echo "Now: sudo pkg install sacl.lapp"
else echo "Now: sudo pkg install --allow-untrusted sacl.lapp   (it is not signed: no key)"; fi
[ "$WHAT" = test ] || exit 0

# ---- Tests ------------------------------------------------------------------------
echo "The tests"
T=$PWD/build/leptos-test
rm -rf build/leptos-test
mkdir -p $T/pedals $T/cache $T/1 $T/2
cp pedals/*/*.saclpedal $T/pedals/
compile test/test_looper.c pedals/looper/looper.c test/test_pedals.c test/test_effects.c test/test_protect.c test/test_board.c test/test_midi.c
program $T/looper $(objects test/test_looper.c pedals/looper/looper.c src/wav.c)
program $T/protect $(objects test/test_protect.c src/protect.c)
program $T/effects $(objects test/test_effects.c) $LINKED
program $T/pedals-test $(objects test/test_pedals.c src/guard.c) $LINKED
program $T/board $(objects test/test_board.c $ENGINE) $LINKED -lz
program $T/midi $(objects test/test_midi.c app/midi_in.c src/midi.c $ENGINE) $LINKED -lz
CELLS=$PWD/build/bin/sacl-cell CACHE=$T/cache EFFECTS=$L
if [ -n "$LINKED" ]; then CELLS=$T/sacl-cell CACHE=- EFFECTS=-; program $CELLS $(objects $CELL) $LINKED; fi
FAILED=0
try() {         # try WHAT COMMAND...: its last line is to be "0 failed"
    NAME=$1; shift
    "$@" > $T/out 2>&1 || true
    if [ "$(tail -n 1 $T/out)" = "0 failed" ]; then echo "PASS $NAME ($(grep -c "^PASS" $T/out) checks)"
    else FAILED=$((FAILED + 1)); echo "FAIL $NAME"; grep -v "^PASS" $T/out | tail -n 15; fi
}
try "the looper" $RUN $T/looper
try "the volume and the speakers' protection" $RUN $T/protect
try "gate, compressor, delay and limiter" $RUN $T/effects $EFFECTS
try "the other pedals" $RUN $T/pedals-test $EFFECTS
try "MIDI" $RUN $T/midi $T/pedals $CACHE
try "boards" $RUN $T/board $T/pedals $CACHE boards $T/1
export SACL_CELL=$CELLS
try "boards, each pedal in a process of its own; a crash, a stuck one" $RUN $T/board $T/pedals $CACHE boards $T/2
if [ $FAILED = 0 ]; then echo "all tests pass"; else echo "$FAILED of 7 tests FAILED"; exit 1; fi
