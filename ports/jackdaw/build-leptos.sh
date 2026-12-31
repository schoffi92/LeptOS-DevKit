#!/bin/sh
# build-leptos.sh - jackdaw.lapp, built on LeptOS itself (build.sh is for Linux
# and WSL). Run by LeptOS's devkit, with Jackdaw's source unpacked in upstream/
# and leptos.patch applied (ports/README.md).
set -e
. ../leptos.sh
rm -rf build pack jackdaw.lapp
mkdir -p build/ttf pack
check_leptos_cc
U=$PWD/upstream

# SDL's library for text, as in build.sh: one file, in the program.
curl -fsSL -o build/ttf.tar.gz https://github.com/libsdl-org/SDL_ttf/releases/download/release-2.24.0/SDL2_ttf-2.24.0.tar.gz
[ "$(sha256sum build/ttf.tar.gz | cut -d ' ' -f 1)" = 0b2bf1e7b6568adbdbc9bb924643f79d9dedafe061fa1ed687d1d9ac4e453bfd ] || {
    echo "build-leptos.sh: SDL_ttf: not the file it was" >&2; exit 1; }
for f in SDL_ttf.c SDL_ttf.h LICENSE.txt; do
    tar xzOf build/ttf.tar.gz "SDL2_ttf-2.24.0/$f" > "build/ttf/$f"
done
# SDL's headers before January 2027 do not suit TinyCC: SDL_AudioCVT is not laid
# out as in the library, and SDL_Swap16 has assembly it does not take.
cp -r /usr/include/SDL2 build/SDL2
sed -i 's/^#if defined(__GNUC__) && !defined(__CHERI_PURE/#if !defined(__CHERI_PURE/' build/SDL2/SDL_audio.h
sed -i 's/^#elif defined(__x86_64__)$/#elif defined(__x86_64__) \&\& !defined(__TINYC__)/' build/SDL2/SDL_endian.h

{ sed '/^#/d; s|^|upstream/|' sources-leptos.txt; echo build/ttf/SDL_ttf.c; echo leptos.c; echo midi/portmidi.c; echo midi/sacl/midi.c; } > build/main.list
eval "set -- $(tr '\n' ' ' < flags-leptos.txt)"
compile main build/main.list -O2 -w "$@" -DTTF_USE_HARFBUZZ=0 -I"$PWD/midi" -I"$U/src" -I"$U/gui/src" \
    -I"$PWD/build/SDL2" -I"$PWD/build/ttf" $(pkg-config --cflags sdl2 freetype2)
sed "s|.*/|build/main/|; s|\.c\$|.o|" build/main/list > build/objects
leptos-cc -o build/jackdaw @build/objects $(pkg-config --libs sdl2 freetype2) -lm
strip -o pack/jackdaw build/jackdaw

# The list of files, from manifest.json: a command takes 64 words at most.
{
    echo bin/jackdaw=pack/jackdaw
    echo share/doc/jackdaw/LICENSE=upstream/LICENSE
    echo share/doc/jackdaw/LICENSE.SDL_ttf=build/ttf/LICENSE.txt
    sed -n 's|.*"path": "share/jackdaw/\([^"]*\)".*|share/jackdaw/\1=upstream/\1|p' manifest.json
} > build/files
mkpack jackdaw.lapp manifest.json @build/files
rm -rf pack
