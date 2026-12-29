#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# build.sh - the pedals for LeptOS: in each folder of pedals/, an effect
# (.saclfx) and the pedal (.saclpedal); and build/bin/fxrun and boardrun,
# which run an effect and a pedalboard on a WAV file.
#
#   ./build.sh          build (Linux or WSL: needs gcc and python3)
#   ./build.sh test     and test, on this machine and in the simulator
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
    "$DK/bin/leptos-cc" $FLAGS -o build/bin/boardrun tools/boardrun.c src/board.c src/shelf.c src/pack.c src/json.c \
        src/guard.c src/wav.c src/record.c src/out.c -lgfx -lz -lm &&
    strip build/bin/boardrun
}
fxrun & ALL=$!
boardrun & ALL="$ALL $!"
for P in pedals/*/; do pedal "${P%/}" & ALL="$ALL $!"; done
BAD=0
for J in $ALL; do wait "$J" || BAD=1; done
[ $BAD = 0 ] || exit 1
[ "$1" = test ] || exit 0
exec bash test/run_tests.sh
