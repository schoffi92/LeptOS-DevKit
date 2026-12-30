#!/bin/sh
# build.sh - XZ Utils for LeptOS, as a pack (xz.lapp): /apps/xz/bin/xz.
#
#   ./build.sh            fetch, patch, build: xz.lapp
#   ./build.sh clean      remove what it made
#
# Needs curl, git, gcc, make and binutils: run it on Linux or in
# WSL. The pack is signed with $PACK_KEY (default ~/.config/leptos/pack.key)
# if that exists (docs/pack_keys.md).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
NAME=xz
VERSION=5.8.5
URL=https://github.com/tukaani-project/xz/releases/download/v$VERSION/xz-$VERSION.tar.gz
SHA256=7393bd41ebac79c9817547f27b599a55db5574978f5902453f5a9e6665fec789
. "$HERE/../port.sh"

build() {
    mkdir -p b pack/bin pack/share/doc/xz; cd b
    "$T/dk/bin/leptos-cc" -O2 -Wall -c "$HERE/leptos.c" -o leptos.o
    log configure ../src/configure $X CC="$T/dk/bin/leptos-cc" CPPFLAGS="$ND" gl_cv_cc_visibility=no \
        --prefix=/apps/xz --disable-shared --disable-nls --disable-doc LIBS="$T/b/leptos.o"
    cp config.h "$HERE/build/"                   # for ../mk-leptos.sh
    log make make -j "$JOBS"
    strip -o ../pack/bin/xz src/xz/xz
    cp "$HERE/LICENSE" ../pack/share/doc/xz/
}
port_main "$@"
