#!/bin/sh
# build.sh - OpenAL Soft for LeptOS: the static library and its headers
# (dist/), with a backend of its own for LeptOS's playback service
# (audiod), and openal.lapp: openal-info, altonegen and altest, to try it
# on LeptOS. Built with the devkit's toolchain file (cmake/leptos.cmake).
#
#   ./build.sh            fetch, patch, build: dist/ and openal.lapp
#   ./build.sh install    and put it in the devkit: include/AL/,
#                         lib/libopenal.a, lib/pkgconfig/openal.pc
#   ./build.sh clean      remove what it made (not what it installed)
#
# Needs git, curl, ninja, gcc and binutils: run it on Linux or in WSL.
# OpenAL Soft needs CMake 3.26 or later: $CMAKE, else the cmake on PATH if
# it is new enough, else CMake 3.31.8 for Linux, fetched into host-cmake/.
# The pack is signed with $PACK_KEY (default ~/.config/leptos/pack.key) if
# that exists (docs/pack_keys.md).
set -e

VERSION=1.24.3
CMAKE_VERSION=3.31.8
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
SRC=$HERE/upstream
BUILD=${BUILD:-$HERE/build}
DIST=$HERE/dist
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}
MODE=$1

if [ "$MODE" = clean ]; then
    rm -rf "$SRC" "$BUILD" "$DIST" "$HERE/host-cmake" "$HERE/openal.lapp" "$HERE/pack"
    exit 0
fi

# ---- CMake 3.26 or later -------------------------------------------------
cmake_ok() {    # is $1 cmake 3.26 or later?
    v=$("$1" --version 2>/dev/null | sed -n 's/^cmake version \([0-9]*\)\.\([0-9]*\).*/\1 \2/p')
    [ -n "$v" ] && set -- $v && { [ "$1" -gt 3 ] || { [ "$1" -eq 3 ] && [ "$2" -ge 26 ]; }; }
}
if [ -z "$CMAKE" ]; then
    if cmake_ok cmake; then
        CMAKE=$(command -v cmake)
    else
        if ! cmake_ok "$HERE/host-cmake/bin/cmake"; then
            rm -rf "$HERE/host-cmake"
            mkdir -p "$HERE/host-cmake"
            fetch_tar "https://github.com/Kitware/CMake/releases/download/v$CMAKE_VERSION/cmake-$CMAKE_VERSION-linux-x86_64.tar.gz" \
                630615d8e98ac33eba7fbe472626dff5c899c85af3c024585ae109166a6909d0 "$HERE/host-cmake" --strip-components=1
        fi
        CMAKE=$HERE/host-cmake/bin/cmake
    fi
fi

# ---- Source ----------------------------------------------------------------
if [ ! -d "$SRC" ]; then
    fetch_git https://github.com/kcat/openal-soft.git "$VERSION" \
        dc7d7054a5b4f3bec1dc23a42fd616a0847af948 "$SRC"
    git -C "$SRC" tag pristine
fi
cd "$SRC"
# A folder that is not its own repository would be taken as a folder of
# the devkit's, and git apply would skip every path in it, saying nothing.
[ "$(git rev-parse --show-toplevel 2>/dev/null)" = "$(pwd -P)" ] || {
    echo "build.sh: $SRC is not a git repository: ./build.sh clean, then again" >&2; exit 1; }
if git apply --check "$HERE/leptos.patch" 2>/dev/null; then
    git apply "$HERE/leptos.patch"
elif ! git apply --reverse --check "$HERE/leptos.patch" 2>/dev/null; then
    echo "build.sh: leptos.patch applies neither way to $SRC: is it $VERSION?" >&2
    exit 1
fi                                      # (else: already applied)
# The new files: the LeptOS backend (alc/backends/leptos.*).
cp -R "$HERE/files/." "$SRC/"

# ---- Build -----------------------------------------------------------------
use_port libcxx lib/libc++.a
fresh openal "$BUILD"
"$CMAKE" -S "$SRC" -B "$BUILD" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$DK/cmake/leptos.cmake" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_FLAGS="-ffile-prefix-map=$SRC/=" -DCMAKE_CXX_FLAGS="-ffile-prefix-map=$SRC/=" \
    -DLIBTYPE=STATIC \
    -DALSOFT_UTILS=ON -DALSOFT_NO_CONFIG_UTIL=ON \
    -DALSOFT_EXAMPLES=ON \
    -DALSOFT_INSTALL=OFF -DALSOFT_UPDATE_BUILD_VERSION=OFF > "$BUILD.configure.log" || {
    cat "$BUILD.configure.log" >&2; exit 1; }
mv "$BUILD.configure.log" "$BUILD/configure.log"
grep -q "LeptOS (audiod)" "$BUILD/configure.log" || {
    echo "build.sh: the LeptOS backend is not in the build ($BUILD/configure.log)" >&2; exit 1; }
"$CMAKE" --build "$BUILD" --target OpenAL openal-info altonegen
echo "$CMAKE" > "$BUILD/.cmake"           # for test/run_host_tests.sh
"$DK/bin/leptos-c++" -O2 -o "$BUILD/altest" -x c "$HERE/test/altest.c" -x none \
    -I"$SRC/include" -DAL_LIBTYPE_STATIC "$BUILD/libopenal.a" -lgfx

# ---- dist/: the library for programs of yours ------------------------------
# libopenal.a is C++ inside: a C program links libc++ too (leptos-c++ does
# that by itself). Sound goes through libgfx (audiod).
rm -rf "$DIST"
mkdir -p "$DIST/include" "$DIST/lib/pkgconfig"
cp -R "$SRC/include/AL" "$DIST/include/"
cp "$BUILD/libopenal.a" "$DIST/lib/"
cat > "$DIST/lib/pkgconfig/openal.pc" <<PC
prefix=\${pcfiledir}/../..
libdir=\${prefix}/lib
includedir=\${prefix}/include

Name: OpenAL
Description: OpenAL Soft, 3D audio, on LeptOS's audiod
Version: $VERSION
Libs: -L\${libdir} -lopenal -lgfx -lc++ -lc++abi -lunwind -lm
Cflags: -I\${includedir} -I\${includedir}/AL -DAL_LIBTYPE_STATIC
PC

port_made openal

# ---- openal.lapp: openal-info, altonegen, altest ---------------------------
cd "$HERE"
rm -rf pack
mkdir -p pack
for p in openal-info altonegen altest; do strip -o "pack/$p" "$BUILD/$p"; done
set -- bin/openal-info=pack/openal-info bin/altonegen=pack/altonegen bin/altest=pack/altest \
    share/doc/openal/COPYING="$SRC/COPYING" share/doc/openal/README.md="$HERE/README.md"
for a in "$@"; do
    grep -q "\"path\": \"${a%%=*}\"" manifest.json || {
        echo "build.sh: manifest.json does not list ${a%%=*}" >&2; exit 1; }
done
if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
PACK_KEY=$KEY "$DK/bin/mkpack" openal.lapp manifest.json "$@"
rm -rf pack
if [ -n "$KEY" ]; then
    echo "openal.lapp: signed with $KEY"
else
    echo "openal.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
fi

# ---- install: into the devkit ----------------------------------------------
if [ "$MODE" = install ]; then
    mkdir -p "$DK/include" "$DK/lib/pkgconfig"
    rm -rf "$DK/include/AL"
    cp -R "$DIST/include/AL" "$DK/include/"
    cp "$DIST/lib/libopenal.a" "$DK/lib/"
    cp "$DIST/lib/pkgconfig/openal.pc" "$DK/lib/pkgconfig/"
    echo "installed: include/AL/, lib/libopenal.a, lib/pkgconfig/openal.pc"
fi
echo "dist/include/AL, dist/lib/libopenal.a, openal.lapp: done"
