#!/bin/sh
# build.sh - Ninja for LeptOS, as a pack (ninja.lapp): /apps/ninja/bin/ninja.
#
#   ./build.sh            fetch, patch, build: ninja.lapp
#   ./build.sh clean      remove what it made
#
# Needs ports/clang built, and cmake, ninja (or make), curl, git and binutils: run it on Linux or in
# WSL. The pack is signed with $PACK_KEY (default ~/.config/leptos/pack.key)
# if that exists (docs/pack_keys.md).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
NAME=ninja
VERSION=1.13.2
URL=https://github.com/ninja-build/ninja/archive/refs/tags/v$VERSION.tar.gz
SHA256=974d6b2f4eeefa25625d34da3cb36bdcebe7fbce40f4c16ac0835fd1c0cbae17
CLANG=1
. "$HERE/../port.sh"

build() {
    mkdir -p b pack/bin pack/share/doc/ninja
    cat > tc.cmake <<X
include("$T/dk/cmake/leptos.cmake")
set(CMAKE_C_COMPILER "$T/dk/bin/leptos-clang")
set(CMAKE_CXX_COMPILER "$T/dk/bin/leptos-clang++")
X
    log cmake "${CMAKE:-cmake}" -S src -B b -DCMAKE_TOOLCHAIN_FILE="$T/tc.cmake" -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_TESTING=OFF -DHAVE_PPOLL=1 -DCMAKE_CXX_FLAGS="-DNINJA_CONTENT_TIMES -I$HERE/../compat-c++"
    log build "${CMAKE:-cmake}" --build b -j "$JOBS" --target ninja
    strip -R .comment -o pack/bin/ninja b/ninja
    cp "$HERE/LICENSE" pack/share/doc/ninja/
}
port_main "$@"
