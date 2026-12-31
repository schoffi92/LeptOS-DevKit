#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# build.sh - on Debian, Ubuntu, other Linux (WSL too) and FreeBSD.
#
#   ./build.sh native   for this system: the pedals' effects in build/SYSTEM,
#                       and in build/SYSTEM/bin the tools boardrun, fxrun and
#                       cellbench, sacl-midi and sacl-cell. Needs a C compiler and zlib
#   ./build.sh          the same, and packs the pedals (needs python3): in
#                       each folder of pedals/ an effect (.saclfx) and the
#                       pedal (.saclpedal). With LeptOS's devkit, in
#                       $LEPTOS_DEVKIT or beside this folder, also all for
#                       LeptOS: its tools in build/bin, and sacl.lapp, the
#                       window with all pedals in it, signed with $PACK_KEY
#                       (default ~/.config/leptos/pack.key) if that exists
#                       (the devkit's docs/pack_keys.md)
#   ./build.sh test     and tests: here, and LeptOS's in its simulator
#   test/run_window_tests.sh   the window (after the devkit's ports/vnc/build.sh)
#
# On LeptOS itself: ./build-leptos.sh
#
# CC is the compiler: GCC 9 to 15 and clang are known to do; LeptOS's own,
# TinyCC, with build-leptos.sh.
#
# A pack gets the effect for each SYSTEM that build/ has it for. To have more
# than this one's, run "build.sh native" there and copy its build/SYSTEM here
# (cp -p, scp -p). One that is older than its source is left out.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
cd "$HERE"
SYSTEM=$(sh tools/system.sh)
N=build/$SYSTEM
CC=${CC:-cc}
FLAGS="-std=gnu11 -O2 -Wall -Wextra -Wshadow -Iinclude -Isrc"
. tools/sources.sh

ALL=
job() { "$@" & ALL="$ALL $!"; }
done_all() { for J in $ALL; do wait "$J" || exit 1; done; ALL=; }

mkdir -p "$N/bin"
for P in pedals/*/; do ID=$(id "$P"); job "$CC" $FLAGS -fPIC -shared -o "$N/$ID.so" "$P$ID.c" -lm; done
job "$CC" $FLAGS -o "$N/bin/fxrun" $FXRUN -ldl -lm
job "$CC" $FLAGS -o "$N/bin/boardrun" tools/boardrun.c $ENGINE -ldl -lz -lpthread -lm
job "$CC" $FLAGS -o "$N/bin/cellbench" tools/cellbench.c $ENGINE -ldl -lz -lpthread -lm
job "$CC" $FLAGS -o "$N/bin/sacl-midi" $MIDI
job "$CC" $FLAGS -o "$N/bin/sacl-cell" $CELL -ldl -lpthread -lm
done_all
[ "$1" != native ] || exit 0

LEPTOS=
if [ -n "$LEPTOS_DEVKIT" ] || [ -f ../LeptOS-DevKit/bin/leptos-cc ]; then . tools/devkit.sh; LEPTOS=1; fi
if [ -n "$LEPTOS" ]; then
    LCC="$DK/bin/leptos-cc"
    stripped() { OUT=$1; shift; "$LCC" $FLAGS -o "$OUT" "$@" && strip "$OUT"; }
    L=build/leptos-x86_64
    mkdir -p "$L" build/bin build/test
    for P in pedals/*/; do ID=$(id "$P"); job stripped "$L/$ID.so" -fPIC -shared "$P$ID.c" -lm; done
    job stripped build/bin/fxrun $FXRUN $OUT -lgfx -lm
    job stripped build/bin/boardrun tools/boardrun.c $ENGINE $OUT -lgfx -lz -lm
    job stripped build/bin/cellbench tools/cellbench.c $ENGINE -lz -lm
    job stripped build/bin/sacl-cell $CELL -lm
    job stripped build/bin/sacl-midi $MIDI
    job stripped build/bin/sacl -Iapp $APP -lmgf -lsound -lgfx -limage -lz -lm
    done_all
    # The simulator opens only libraries a program was linked with: this is for it.
    job "$LCC" $FLAGS -Iapp -o build/test/sacl $APP -lmgf -lsound -lgfx -limage -lz -lm
    job "$LCC" $FLAGS -o build/test/sacl-cell $CELL -lm -Wl,--no-as-needed "$L"/*.so
fi

for P in pedals/*/; do
    ID=$(id "$P")
    set --  "$1"
    for F in build/*-*/"$ID.so"; do
        S=${F#build/}; S=${S%/*}
        if [ "$F" -ot "$P$ID.c" ] || [ "$F" -ot include/sacl_effect.h ]; then echo "$F is older than its source: left out" >&2
        else set -- "$@" "$S=$F"; fi
    done
    WHAT=$1; shift
    job python3 tools/pack_pedal.py "${P%/}" LICENSE "$@"
    set -- "$WHAT"
done
done_all

if [ -n "$LEPTOS" ]; then
    set -- "$1" "bin/sacl=build/bin/sacl" "bin/sacl-cell=build/bin/sacl-cell" "bin/sacl-midi=build/bin/sacl-midi" "share/doc/sacl/LICENSE=LICENSE" "share/doc/sacl/LICENSE.LGPL=LICENSE.LGPL"
    for F in boards/*.saclboard; do set -- "$@" "share/sacl/$F=$F"; done
    for F in pedals/*/*.saclpedal; do set -- "$@" "share/sacl/pedals/$(basename "$F")=$F"; done
    WHAT=$1; shift
    PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}
    [ -f "$PACK_KEY" ] || PACK_KEY=
    PACK_KEY=$PACK_KEY "$DK/bin/mkpack" sacl.lapp app/manifest.json "$@"
    [ -n "$PACK_KEY" ] || echo "sacl.lapp: NOT signed: pkg install --allow-untrusted"
    set -- "$WHAT"
else
    echo "No LeptOS devkit (LEPTOS_DEVKIT): nothing made for LeptOS"
fi
[ "$1" = test ] || exit 0
if [ -n "$LEPTOS" ]; then exec bash test/run_tests.sh; fi
exec sh test/run_native_tests.sh
