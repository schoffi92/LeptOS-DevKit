#!/bin/sh
# build.sh - CMake for LeptOS, as a pack (cmake.lapp): bin/cmake, bin/ctest
# and bin/cpack, run as /apps/cmake/bin/cmake once the pack is installed.
# Built with the devkit's toolchain file (cmake/leptos.cmake) and C++
# (leptos-c++, libc++: ports/libcxx), on LeptOS's own libcurl and zlib and
# the devkit's libuv (ports/libuv, built first if it isn't).
#
#   ./build.sh            fetch, patch, build: cmake.lapp
#   ./build.sh clean      remove the source and build (not ports/libuv's)
#
# Needs curl, git, a CMake of 3.13 or later, ninja (or make), gcc, g++ and
# binutils: run it on Linux or in WSL. WORK (default: ports/cmake/work)
# holds the source and the build: on WSL, a folder in Linux's own file
# system (WORK=~/leptos-cmake) builds several times faster than one under
# /mnt. JOBS (default: every CPU) limits the compile jobs; on WSL, if
# Windows runs short of memory, JOBS=6. The pack is signed with $PACK_KEY
# (default ~/.config/leptos/pack.key) if that exists (docs/pack_keys.md).
set -e

VERSION=3.31.8
SERIES=3.31
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
WORK=${WORK:-$HERE/work}
SRC=$WORK/cmake-$VERSION
BUILD=$WORK/build
STAGE=$WORK/stage
JOBS=${JOBS:-$(nproc)}
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}
UV=$DK/ports/libuv/dist

if [ "$1" = clean ]; then
    rm -rf "$WORK" "$HERE/cmake.lapp" "$HERE/pack"
    exit 0
fi
mkdir -p "$WORK"

# ---- What it builds on ---------------------------------------------------------
[ -f "$DK/include/c++/v1/__config" ] || {
    echo "build.sh: no libc++ in the devkit: run ports/libcxx/build.sh first" >&2; exit 1; }
# libuv again when LeptOS's libc is newer than it.
if [ ! -f "$UV/lib/libuv.a" ] || [ "$DK/lib/libc.so" -nt "$UV/lib/libuv.a" ]; then
    "$DK/ports/libuv/build.sh"
fi
v=$(cmake --version 2>/dev/null | sed -n 's/^cmake version \([0-9]*\)\.\([0-9]*\).*/\1 \2/p')
set -- $v
[ -n "$v" ] && { [ "$1" -gt 3 ] || { [ "$1" -eq 3 ] && [ "$2" -ge 13 ]; }; } || {
    echo "build.sh: needs CMake 3.13 or later on this machine" >&2; exit 1; }

# ---- Source ------------------------------------------------------------
if [ ! -f "$SRC/.fetched" ]; then
    rm -rf "$SRC"
    echo "fetching CMake $VERSION"
    curl -fsSL "https://github.com/Kitware/CMake/releases/download/v$VERSION/cmake-$VERSION.tar.gz" \
        | tar -xz -C "$WORK"
    ( cd "$SRC" && git init -q && git config core.autocrlf false && git add -A && \
      git -c user.name=build -c user.email=build@localhost commit -qm "CMake $VERSION" )
    touch "$SRC/.fetched"
fi
cd "$SRC"
# A folder that is not its own repository would be taken as a folder of
# the devkit's, and git apply would skip every path in it, saying nothing.
[ "$(git rev-parse --show-toplevel 2>/dev/null)" = "$(pwd -P)" ] || {
    echo "build.sh: $SRC is not a git repository: ./build.sh clean, then again" >&2; exit 1; }
if git apply --check "$HERE/leptos.patch" 2>/dev/null; then
    git apply "$HERE/leptos.patch"
elif ! git apply --reverse --check "$HERE/leptos.patch" 2>/dev/null; then
    echo "build.sh: leptos.patch applies neither way to $SRC: is it CMake $VERSION?" >&2
    exit 1
fi                                      # (else: already applied)

# ---- Build -------------------------------------------------------------
# UNIX: leptos.cmake's system is Generic, which CMake's own build would take
# for Windows (kwsys's ProcessWin32.c). curl and zlib: LeptOS's own
# (lib/libcurl.so, lib/libz.so); the rest is CMake's bundled copies.
# A new build when LeptOS's libc is newer than the cache: CMake keeps what
# its checks found (HAVE_FCHMOD, ...), and a new devkit changes that.
if [ -f "$BUILD/CMakeCache.txt" ] && [ "$DK/lib/libc.so" -nt "$BUILD/CMakeCache.txt" ]; then
    rm -rf "$BUILD"
fi
if command -v ninja >/dev/null; then GEN=Ninja; else GEN="Unix Makefiles"; fi
cmake -S "$SRC" -B "$BUILD" -G "$GEN" \
    -DCMAKE_TOOLCHAIN_FILE="$DK/cmake/leptos.cmake" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_FLAGS="-ffile-prefix-map=$SRC/=" -DCMAKE_CXX_FLAGS="-ffile-prefix-map=$SRC/=" \
    -DCMAKE_INSTALL_PREFIX=/apps/cmake \
    -DUNIX=1 \
    -DBUILD_TESTING=OFF -DBUILD_CursesDialog=OFF -DBUILD_QtDialog=OFF \
    -DCMAKE_USE_SYSTEM_CURL=ON \
    -DCMAKE_USE_SYSTEM_LIBUV=ON \
    -DLibUV_INCLUDE_DIR="$UV/include" -DLibUV_LIBRARY="$UV/lib/libuv.a"
cmake --build "$BUILD" -- -j"$JOBS"
rm -rf "$STAGE"
DESTDIR=$STAGE cmake --install "$BUILD" >/dev/null
P=$STAGE/apps/cmake

# ---- cmake.lapp --------------------------------------------------------------
# A pack holds at most 256 files: CMake's own (Modules, Templates, Help, some
# 3800) go in as one archive, with a hash of it beside it; cmake unpacks it
# into ~/.cache/cmake-$VERSION-<hash> the first time it runs (leptos.patch,
# cmSystemTools.cxx).
cd "$HERE"
rm -rf pack
mkdir -p pack
for b in cmake ctest cpack; do
    strip -o "pack/$b" "$P/bin/$b"
done
tar --owner=0 --group=0 --numeric-owner -czf "pack/cmake-$SERIES.tar.gz" -C "$P/share/cmake-$SERIES" .
sha256sum "pack/cmake-$SERIES.tar.gz" | cut -c1-16 > "pack/cmake-$SERIES.id"
if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
set -- bin/cmake=pack/cmake bin/ctest=pack/ctest bin/cpack=pack/cpack \
    "share/cmake-$SERIES.tar.gz=pack/cmake-$SERIES.tar.gz" \
    "share/cmake-$SERIES.id=pack/cmake-$SERIES.id"
for f in $(cd "$P" && find "doc/cmake-$SERIES" -type f | sort); do
    set -- "$@" "$f=$P/$f"
done
PACK_KEY=$KEY "$DK/bin/mkpack" cmake.lapp manifest.json "$@"
rm -rf pack
if [ -n "$KEY" ]; then
    echo "cmake.lapp: signed with $KEY"
else
    echo "cmake.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
fi
