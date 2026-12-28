#!/bin/sh
# build.sh - 7-Zip for LeptOS, as a pack (7zz.lapp): /apps/7zz/bin/7zz.
#
#   ./build.sh            fetch, patch, build: 7zz.lapp
#   ./build.sh clean      remove what it made
#
# Needs ports/clang built, and curl, git, make, xz and binutils: run it on Linux or in
# WSL. The pack is signed with $PACK_KEY (default ~/.config/leptos/pack.key)
# if that exists (docs/pack_keys.md).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
NAME=7zz
VERSION=26.06
URL=https://github.com/ip7z/7zip/releases/download/$VERSION/7z$(echo $VERSION | tr -d .)-src.tar.xz
SHA256=a4e374c8f864f51df48c2cfd0e1413ec3b2ea030deae852d6a655402ebb61ac4
STRIP=0
CLANG=1
. "$HERE/../port.sh"

build() {
    mkdir -p pack/bin pack/share/doc/7zz
    "$T/dk/bin/leptos-clang" -O2 -Wall -c "$HERE/leptos.c" -o leptos.o
    cd src/CPP/7zip/Bundles/Alone2
    mkdir -p b/g
    log make make -j "$JOBS" -f ../../cmpl_gcc.mak \
        CC="$T/dk/bin/leptos-clang -DZ7_AFFINITY_DISABLE" \
        CXX="$T/dk/bin/leptos-clang++ -DZ7_AFFINITY_DISABLE -I$HERE/../compat-c++" \
        CFLAGS_WARN_WALL= CFLAGS_WARN= LFLAGS_STRIP= LDFLAGS_STATIC= LIB2="$T/leptos.o"
    cd "$T"
    strip -R .comment -o pack/bin/7zz src/CPP/7zip/Bundles/Alone2/b/g/7zz
    cp "$HERE/LICENSE" src/DOC/copying.txt src/DOC/unRarLicense.txt pack/share/doc/7zz/
}
port_main "$@"
