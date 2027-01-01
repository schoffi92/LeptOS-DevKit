#!/bin/sh
# build.sh - QuickJS-ng for LeptOS: qjs (the interpreter and REPL) and qjsc,
# built with the devkit's CMake toolchain (cmake/leptos.cmake), and qjs.lapp.
#
#   ./build.sh            fetch, patch, build, pack
#   ./build.sh clean      remove what it made
#
# Needs git, cmake, ninja (or make), gcc and binutils: run it on Linux or
# in WSL. The pack is signed with $PACK_KEY (default
# ~/.config/leptos/pack.key) if that exists (docs/pack_keys.md).
set -e

VERSION=v0.18.0
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
SRC=$HERE/upstream
BUILD=$HERE/build
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}

if [ "$1" = clean ]; then
    rm -rf "$BUILD" "$HERE/qjs.lapp" "$HERE/qjs.stripped"
    exit 0
fi

# The source, at the release the patch is made for.
if [ ! -d "$SRC" ]; then
    fetch_git https://github.com/quickjs-ng/quickjs.git "$VERSION" \
        d7215b0ad3fc2c562e8317fd9bca058fd4863804 "$SRC"
fi
cd "$SRC"
if git apply --check "$HERE/leptos.patch" 2>/dev/null; then
    git apply "$HERE/leptos.patch"
elif ! git apply --reverse --check "$HERE/leptos.patch" 2>/dev/null; then
    echo "build.sh: leptos.patch applies neither way to $SRC: is it $VERSION?" >&2
    exit 1
fi                                      # (else: already applied)

fresh quickjs-ng "$BUILD"
if command -v ninja >/dev/null; then GEN=Ninja; else GEN="Unix Makefiles"; fi
cmake -S "$SRC" -B "$BUILD" -G "$GEN" \
    -DCMAKE_TOOLCHAIN_FILE="$DK/cmake/leptos.cmake" \
    -DCMAKE_BUILD_TYPE=Release \
    -DQJS_ENABLE_INSTALL=OFF \
    -DQJS_LEPTOS_MGF="$HERE/quickjs-mgf.c"
cmake --build "$BUILD" --target qjs_exe qjsc

cd "$HERE"
strip -o qjs.stripped "$BUILD/qjs"
if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
PACK_KEY=$KEY "$DK/bin/mkpack" qjs.lapp manifest.json bin/qjs=qjs.stripped \
    share/qjs/examples/notes.js=examples/notes.js \
    share/doc/qjs/LICENSE=LICENSE
rm -f qjs.stripped
if [ -n "$KEY" ]; then
    echo "qjs.lapp: signed with $KEY"
else
    echo "qjs.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
fi
