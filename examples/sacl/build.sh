#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# build.sh - the pedals for LeptOS: in each folder of pedals/, an effect
# (.saclfx) and the pedal (.saclpedal); build/bin/fxrun and boardrun, which
# run an effect and a pedalboard on a WAV file; and sacl.lapp, the window with
# all pedals in it, signed with $PACK_KEY (default ~/.config/leptos/pack.key)
# if that exists (docs/pack_keys.md).
#
#   ./build.sh          build (Linux or WSL: needs gcc and python3)
#   ./build.sh test     and test, on this machine and in the simulator
#   test/run_window_tests.sh   the window (after ../../ports/vnc/build.sh)
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
cd "$HERE"
mkdir -p build/bin build/host build/leptos
FLAGS="-std=gnu11 -O2 -Wall -Wextra -Wshadow -Iinclude -Isrc"

pedal() {   # pedal FOLDER
    ID=$(python3 -c 'import json, sys; print(json.load(open(sys.argv[1]))["id"])' "$1/effect.json") &&
    "$DK/bin/leptos-cc" $FLAGS -fPIC -shared -o "build/leptos/$ID.so" "$1/$ID.c" -lm &&
    strip "build/leptos/$ID.so" &&
    gcc $FLAGS -fPIC -shared -o "build/host/$ID.so" "$1/$ID.c" -lm &&
    HOST_SO=build/host/$ID.so python3 tools/pack_pedal.py "$1" "build/leptos/$ID.so" LICENSE
}
fxrun() {
    "$DK/bin/leptos-cc" $FLAGS -o build/bin/fxrun tools/fxrun.c src/guard.c src/wav.c src/record.c src/out.c -lgfx -lm &&
    strip build/bin/fxrun
}
boardrun() {
    "$DK/bin/leptos-cc" $FLAGS -o build/bin/boardrun tools/boardrun.c $ENGINE src/out.c -lgfx -lz -lm &&
    strip build/bin/boardrun
}
ENGINE="src/board.c src/shelf.c src/effect.c src/cell.c src/wire.c src/pack.c src/json.c src/guard.c src/wav.c src/record.c"
CELL="tools/cell.c src/effect.c src/wire.c -lm"
APP="app/sacl.c app/player.c app/draw.c $ENGINE src/out.c"
cell() { "$DK/bin/leptos-cc" $FLAGS -o build/bin/sacl-cell $CELL && strip build/bin/sacl-cell; }
app() { "$DK/bin/leptos-cc" $FLAGS -Iapp -o build/bin/sacl $APP -lmgf -lgfx -limage -lz -lm && strip build/bin/sacl; }
fxrun & ALL=$!
app & ALL="$ALL $!"
cell & ALL="$ALL $!"
boardrun & ALL="$ALL $!"
for P in pedals/*/; do pedal "${P%/}" & ALL="$ALL $!"; done
BAD=0
for J in $ALL; do wait "$J" || BAD=1; done
[ $BAD = 0 ] || exit 1
# The simulator opens only libraries a program was linked with: this is for it.
mkdir -p build/test
"$DK/bin/leptos-cc" $FLAGS -Iapp -o build/test/sacl $APP -lmgf -lgfx -limage -lz -lm
"$DK/bin/leptos-cc" $FLAGS -o build/test/sacl-cell $CELL -Wl,--no-as-needed build/leptos/*.so
set -- "$1" "bin/sacl=build/bin/sacl" "bin/sacl-cell=build/bin/sacl-cell" "share/doc/sacl/LICENSE=LICENSE" "share/doc/sacl/LICENSE.LGPL=LICENSE.LGPL"
for F in boards/*.saclboard; do set -- "$@" "share/sacl/$F=$F"; done
for F in pedals/*/*.saclpedal; do set -- "$@" "share/sacl/pedals/$(basename "$F")=$F"; done
WHAT=$1; shift
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}
[ -f "$PACK_KEY" ] || PACK_KEY=
PACK_KEY=$PACK_KEY "$DK/bin/mkpack" sacl.lapp app/manifest.json "$@"
[ -n "$PACK_KEY" ] || echo "sacl.lapp: NOT signed: pkg install --allow-untrusted"
set -- "$WHAT"
[ "$1" = test ] || exit 0
exec bash test/run_tests.sh
