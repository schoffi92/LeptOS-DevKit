#!/bin/sh
# build.sh - Schism Tracker for LeptOS, as a pack (schism.lapp).
#
#   ./build.sh            fetch, patch, build: schism.lapp
#   ./build.sh clean      remove what it made
#
# Needs curl, git, gcc, make, pkg-config and binutils: run it on Linux or in
# WSL. The pack is signed with $PACK_KEY (default ~/.config/leptos/pack.key)
# if that exists (docs/pack_keys.md).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
NAME=schism
VERSION=20261217
URL=https://github.com/schismtracker/schismtracker/releases/download/$VERSION/schismtracker-$VERSION.source.tar.gz
SHA256=cf7976635c6476ae4d3a3384c4ba05c612789a8c0281af8638c02125c2e11c5d
. "$HERE/../port.sh"

# The library for Unicode names: small, and in the program.
UTF8PROC_URL=https://github.com/JuliaStrings/utf8proc/releases/download/v2.12.0/utf8proc-2.12.0.tar.gz
UTF8PROC_SHA256=a393fbef160835fb315bc3e91ba8d86f7a73a7cec9e6198b6c60b848b498bfeb

build() {
    if ! echo "$UTF8PROC_SHA256  $SRC/utf8proc.tar" | sha256sum -c --status 2> /dev/null; then
        curl -fsSL -o "$SRC/utf8proc.tar" "$UTF8PROC_URL"
        echo "$UTF8PROC_SHA256  $SRC/utf8proc.tar" | sha256sum -c --quiet
    fi
    mkdir -p b utf8proc pack/bin pack/share/doc/schism
    tar -xf "$SRC/utf8proc.tar" -C utf8proc --strip-components=1
    CC=$T/dk/bin/leptos-cc
    "$CC" -O2 -DUTF8PROC_STATIC -c utf8proc/utf8proc.c -o utf8proc.o
    cd b
    # The help and the font are in the release. LeptOS's FFmpeg, which reads
    # MP3, Ogg and other samples, is loaded when the program starts.
    # No MIDI over the network: LeptOS cannot join a multicast group.
    sed -i 's/use_network=yes/use_network=no/; /define USE_NETWORK 1/d' ../src/configure
    export PKG_CONFIG_LIBDIR="$T/dk/lib/pkgconfig"
    log configure sh ../src/configure $X CC="$CC" CPPFLAGS="$ND" --prefix=/apps/schism \
        --with-sdl2 --enable-sdl2-linking --without-sdl3 --without-sdl12 --without-jack --without-alsa \
        --without-flac --without-gstreamer --disable-tests \
        UTF8PROC_CFLAGS="-DUTF8PROC_STATIC -I$T/utf8proc" UTF8PROC_LIBS="$T/utf8proc.o"
    cp build-config.h "$HERE/build/"      # for ../mk-leptos.sh
    log make make -j "$JOBS"
    strip -o ../pack/bin/schismtracker schismtracker
    cp ../src/COPYING ../pack/share/doc/schism/
    cp ../utf8proc/LICENSE.md ../pack/share/doc/schism/LICENSE.utf8proc
}
port_main "$@"
