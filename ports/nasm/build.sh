#!/bin/sh
# build.sh - NASM for LeptOS, as a pack (nasm.lapp): /apps/nasm/bin/nasm and ndisasm.
#
#   ./build.sh            fetch, patch, build: nasm.lapp
#   ./build.sh clean      remove what it made
#
# Needs curl, git, gcc, make, perl and binutils: run it on Linux or in
# WSL. The pack is signed with $PACK_KEY (default ~/.config/leptos/pack.key)
# if that exists (docs/pack_keys.md).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
NAME=nasm
VERSION=3.02
URL=https://www.nasm.us/pub/nasm/releasebuilds/$VERSION/nasm-$VERSION.tar.xz
SHA256=87336eba53b4acfe917424ab5d500d2b0054d9f5148d35c2273ccf2cfb712f0d
. "$HERE/../port.sh"

build() {
    mkdir -p b pack/bin pack/share/doc/nasm; cd b
    "$T/dk/bin/leptos-cc" -O2 -Wall -c "$HERE/leptos.c" -o leptos.o
    # <endian.h> has no htole64. main must be visible: the start code is libc.so's.
    log configure ../src/configure $X CC="$T/dk/bin/leptos-cc" CPPFLAGS="$ND" \
        ac_cv_header_endian_h=no --prefix=/apps/nasm LIBS="$T/b/leptos.o"
    sed -i 's/-fvisibility=hidden//g' Makefile
    cp config/config.h "$HERE/build/"            # for ../mk-leptos.sh
    log make make -j "$JOBS" nasm ndisasm
    strip -o ../pack/bin/nasm nasm
    strip -o ../pack/bin/ndisasm ndisasm
    cp "$HERE/LICENSE" ../pack/share/doc/nasm/
}
port_main "$@"
