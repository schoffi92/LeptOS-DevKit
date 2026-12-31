#!/bin/sh
# run_host_tests.sh - on Linux, after build.sh: the patched filters and FFT
# give what the original's give.
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir "$T/a" "$T/ttf" "$T/inc"
tar -xf upstream/source.tar -C "$T/a" --strip-components=1
tar -xf upstream/sdl_ttf.tar -C "$T/ttf" --strip-components=1 --wildcards '*/SDL_ttf.h'
cp -r "$T/a" "$T/b"
(cd "$T/b" && git init -q && git apply "$OLDPWD/leptos.patch")
cp -r ../../include/SDL2 "$T/inc/"
flags() { echo "-O2 -w -D_GNU_SOURCE -DJACKDAW_VERSION=\"x\" -I$PWD/midi -I$1/src -I$1/gui/src -I$T/ttf -I$T/inc/SDL2"; }
for v in a b; do
    gcc -shared -fPIC $(flags "$T/$v") -o "$T/$v.so" "$T/$v/src/iir.c" "$T/$v/src/dsp_utils.c"
done
gcc $(flags "$T/a") -o "$T/test" test/dsp_compare.c -ldl -lm
"$T/test" "$T/a.so" "$T/b.so"
