#!/bin/sh
# build.sh - libuv for LeptOS: the static library and its headers (dist/),
# and libuv's own test suite as an app (uv-tests.lapp), built with the
# devkit's toolchain file (cmake/leptos.cmake).
#
#   ./build.sh            fetch, patch, build: dist/ and uv-tests.lapp
#   ./build.sh install    and put it in the devkit: include/uv.h,
#                         include/uv/, lib/libuv.a, lib/pkgconfig/libuv.pc
#   ./build.sh clean      remove what it made (not what it installed)
#
# Needs git, cmake, ninja, gcc and binutils: run it on Linux or in WSL.
# The pack is signed with $PACK_KEY (default ~/.config/leptos/pack.key)
# if that exists (docs/pack_keys.md).
set -e

VERSION=v1.53.0
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
SRC=$HERE/upstream
BUILD=${BUILD:-$HERE/build}
DIST=$HERE/dist
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}
MODE=$1

if [ "$MODE" = clean ]; then
    rm -rf "$SRC" "$BUILD" "$DIST" "$HERE/uv-tests.lapp" "$HERE/pack"
    exit 0
fi

# ---- Source ------------------------------------------------------------
# The release the patch is made for; tagged "pristine" for
# test/run_host_tests.sh, which builds it unpatched too.
if [ ! -d "$SRC" ]; then
    fetch_git https://github.com/libuv/libuv.git "$VERSION" \
        840404ce8ba7cc0204be52389a6cfff9f2c90fb6 "$SRC"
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

# ---- Build -------------------------------------------------------------
fresh libuv "$BUILD"
if command -v ninja >/dev/null; then GEN=Ninja; else GEN="Unix Makefiles"; fi
cmake -S "$SRC" -B "$BUILD" -G "$GEN" \
    -DCMAKE_TOOLCHAIN_FILE="$DK/cmake/leptos.cmake" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_FLAGS="-ffile-prefix-map=$SRC/=" \
    -DLIBUV_BUILD_SHARED=OFF \
    -DBUILD_TESTING=ON
cmake --build "$BUILD" --target uv_a uv_run_tests_a

# ---- dist/: the library for programs of yours ---------------------------
rm -rf "$DIST"
mkdir -p "$DIST/include" "$DIST/lib/pkgconfig"
cp -R "$SRC/include/uv.h" "$SRC/include/uv" "$DIST/include/"
cp "$BUILD/libuv.a" "$DIST/lib/"
cat > "$DIST/lib/pkgconfig/libuv.pc" <<EOF
prefix=\${pcfiledir}/../..
libdir=\${prefix}/lib
includedir=\${prefix}/include

Name: libuv
Description: multi-platform support library with a focus on asynchronous I/O
Version: ${VERSION#v}
Libs: -L\${libdir} -luv
Cflags: -I\${includedir}
EOF

port_made libuv

# ---- uv-tests.lapp: libuv's tests, to run on LeptOS ---------------------
cd "$HERE"
rm -rf pack
mkdir -p pack
strip -o pack/uv_run_tests "$BUILD/uv_run_tests_a"
if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
set -- bin/uv_run_tests=pack/uv_run_tests
for f in "$SRC"/test/fixtures/*; do
    if [ -d "$f" ]; then
        for g in "$f"/*; do
            set -- "$@" "share/uv-tests/test/fixtures/$(basename "$f")/$(basename "$g")=$g"
        done
    else
        set -- "$@" "share/uv-tests/test/fixtures/$(basename "$f")=$f"
    fi
done
PACK_KEY=$KEY "$DK/bin/mkpack" uv-tests.lapp manifest.json "$@" \
    share/doc/uv-tests/LICENSE=LICENSE share/doc/uv-tests/LICENSE-extra="$SRC/LICENSE-extra"
rm -rf pack
if [ -n "$KEY" ]; then
    echo "uv-tests.lapp: signed with $KEY"
else
    echo "uv-tests.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
fi

# ---- install: into the devkit --------------------------------------------
if [ "$MODE" = install ]; then
    mkdir -p "$DK/include" "$DK/lib/pkgconfig"
    rm -rf "$DK/include/uv"
    cp -R "$DIST/include/uv.h" "$DIST/include/uv" "$DK/include/"
    cp "$DIST/lib/libuv.a" "$DK/lib/"
    sed 's|^prefix=.*|prefix=${pcfiledir}/../..|' "$DIST/lib/pkgconfig/libuv.pc" \
        > "$DK/lib/pkgconfig/libuv.pc"
    echo "installed: include/uv.h, include/uv/, lib/libuv.a, lib/pkgconfig/libuv.pc"
fi
echo "dist/include, dist/lib/libuv.a, uv-tests.lapp: done"
