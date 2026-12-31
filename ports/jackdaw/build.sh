#!/bin/sh
# build.sh - Jackdaw for LeptOS, as a pack (jackdaw.lapp).
#
#   ./build.sh            fetch, patch, build: jackdaw.lapp
#   ./build.sh clean      remove what it made
#
# Needs curl, git, gcc, pkg-config and binutils: run it on Linux or in WSL.
# The pack is signed with $PACK_KEY (default ~/.config/leptos/pack.key) if
# that exists (docs/pack_keys.md).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
NAME=jackdaw
COMMIT=7cd4affaeb17d018f53aa8f83465c18b6a4e553e        # 0.8.2; it has no releases
URL=https://github.com/chvolow24/jackdaw/archive/$COMMIT.tar.gz
SHA256=16ab8491146fe760076d1798ff75def1ee4b1735ddf7dc12ca4b8686ab4529f9
. "$HERE/../port.sh"

# SDL's library for text: one file, in the program. FreeType is LeptOS's.
TTF_URL=https://github.com/libsdl-org/SDL_ttf/releases/download/release-2.24.0/SDL2_ttf-2.24.0.tar.gz
TTF_SHA256=0b2bf1e7b6568adbdbc9bb924643f79d9dedafe061fa1ed687d1d9ac4e453bfd

build() {
    if ! echo "$TTF_SHA256  $SRC/sdl_ttf.tar" | sha256sum -c --status 2> /dev/null; then
        curl -fsSL -o "$SRC/sdl_ttf.tar" "$TTF_URL"
        echo "$TTF_SHA256  $SRC/sdl_ttf.tar" | sha256sum -c --quiet
    fi
    mkdir -p ttf o pack/bin pack/share/jackdaw pack/share/doc/jackdaw
    tar -xf "$SRC/sdl_ttf.tar" -C ttf --strip-components=1 --wildcards '*/SDL_ttf.[ch]' '*/LICENSE.txt'
    export PKG_CONFIG_LIBDIR="$T/dk/lib/pkgconfig"
    cat > cc.sh <<EOF
f=\$1
exec "$T/dk/bin/leptos-cc" -O3 -Wall -Wno-format-truncation $ND $(tr '\n' ' ' < "$HERE/flags-leptos.txt") \
    -DTTF_USE_HARFBUZZ=0 -I"$HERE/midi" -Isrc/src -Isrc/gui/src -Ittf \
    $(pkg-config --cflags sdl2 freetype2) -c "\$f" -o "o/\$(basename "\$f" .c).o"
EOF
    { sed '/^#/d; s|^|src/|' "$HERE/sources-leptos.txt"; echo ttf/SDL_ttf.c; for f in leptos.c midi/portmidi.c midi/sacl/midi.c; do echo "$HERE/$f"; done; } > list
    log make xargs -P "$JOBS" -n 1 sh cc.sh < list
    log link dk/bin/leptos-cc -o jackdaw o/*.o $(pkg-config --libs sdl2 freetype2) -lm
    strip -o pack/bin/jackdaw jackdaw
    cp -r src/assets pack/share/jackdaw/
    cp src/LICENSE pack/share/doc/jackdaw/
    cp ttf/LICENSE.txt pack/share/doc/jackdaw/LICENSE.SDL_ttf
}
port_main "$@"
