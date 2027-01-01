#!/bin/sh
# build.sh - GNU nano for LeptOS, as a pack (nano.lapp): the editor, its
# global nanorc and its syntax colouring files. Run as /apps/nano/bin/nano
# once the pack is installed, or from the desktop (it opens a Terminal).
#
#   ./build.sh            fetch, patch, build: nano.lapp
#   ./build.sh clean      remove what it made
#
# Built on ports/ncurses (its dist/, built first if it is not there).
# Needs curl, git, xz, gcc, make, pkg-config and binutils: run it on Linux or
# in WSL. The pack is signed with $PACK_KEY (default
# ~/.config/leptos/pack.key) if that exists (docs/pack_keys.md).
set -e

VERSION=9.4
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
SRC=$HERE/upstream
BUILD=$HERE/build
NC=$DK/ports/ncurses/dist
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}
JOBS=${JOBS:-6}
MODE=$1

if [ "$MODE" = clean ]; then
    rm -rf "$SRC" "$BUILD" "$HERE/nano.lapp" "$HERE/pack"
    exit 0
fi

# ---- ncurses ---------------------------------------------------------------
use_port ncurses ports/ncurses/dist/lib/libncursesw.a

# ---- Source ------------------------------------------------------------
if [ ! -d "$SRC/.git" ]; then
    rm -rf "$SRC"
    mkdir -p "$SRC"
    fetch_tar "https://ftp.gnu.org/gnu/nano/nano-$VERSION.tar.xz" \
        f3b688f50d7458cd6cfcea1200a8dad7405fe92da7036200eb7ecf42480c99be "$SRC" --strip-components=1
    git -C "$SRC" init -q
    git -C "$SRC" config core.autocrlf false
    git -C "$SRC" add -A
    git -C "$SRC" -c user.name=build -c user.email=build@localhost commit -q -m pristine
fi
cd "$SRC"
if git apply --check "$HERE/leptos.patch" 2>/dev/null; then
    git apply "$HERE/leptos.patch"
elif ! git apply --reverse --check "$HERE/leptos.patch" 2>/dev/null; then
    echo "build.sh: leptos.patch applies neither way to $SRC: is it $VERSION?" >&2
    exit 1
fi                                      # (else: already applied)

# ---- Build -------------------------------------------------------------
# leptos.c (what the libc lacks) goes in LIBS, so that configure's link
# tests find those functions as well as nano does.
# gl_cv_stddef_idempotent: gcc 14's own <stddef.h> is enough; gnulib's
# replacement of it does not compile with LeptOS's headers.
rm -rf "$BUILD"
mkdir -p "$BUILD"
cd "$BUILD"
"$DK/bin/leptos-cc" -O2 -Wall -c "$HERE/leptos.c" -o leptos.o
gl_cv_stddef_idempotent=yes "$SRC/configure" --host=x86_64-leptos-linux-gnu \
    --build="$("$SRC/build-aux/config.guess")" \
    CC="$DK/bin/leptos-cc" LIBS="$BUILD/leptos.o" \
    PKG_CONFIG_LIBDIR="$NC/lib/pkgconfig" PKG_CONFIG_PATH= \
    --prefix=/apps/nano --sysconfdir=/apps/nano/etc \
    --disable-nls --enable-utf8 > configure.log
make -j"$JOBS" > make.log

# ---- nano.lapp -------------------------------------------------------------
cd "$HERE"
rm -rf pack
mkdir -p pack
strip -o pack/nano "$BUILD/src/nano"
set -- bin/nano=pack/nano etc/nanorc="$HERE/nanorc" \
    share/doc/nano/COPYING="$SRC/COPYING"
for f in "$SRC"/syntax/*.nanorc; do
    set -- "$@" "share/nano/$(basename "$f")=$f"
done
# The manifest lists every file: check it lists these.
for a in "$@"; do
    grep -q "\"path\": \"${a%%=*}\"" manifest.json || {
        echo "build.sh: manifest.json does not list ${a%%=*}" >&2; exit 1; }
done
if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
PACK_KEY=$KEY "$DK/bin/mkpack" nano.lapp manifest.json "$@"
rm -rf pack
if [ -n "$KEY" ]; then
    echo "nano.lapp: signed with $KEY"
else
    echo "nano.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
fi
