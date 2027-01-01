#!/bin/sh
# build.sh - GNU make for LeptOS, as a pack (make.lapp): bin/make, run as
# /apps/make/bin/make once the pack is installed.
#
#   ./build.sh            fetch, patch, build: make.lapp
#   ./build.sh clean      remove what it made
#
# Needs curl, gcc and binutils (configure and make need a Unix shell): run
# it on Linux or in WSL. The pack is signed with $PACK_KEY (default
# ~/.config/leptos/pack.key) if that exists (docs/pack_keys.md).
# test/run_host_tests.sh runs make's own tests with the same patch and
# LeptOS's limits, on this machine.
set -e

VERSION=4.4.1
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
SRC=$HERE/upstream
BUILD=${BUILD:-$HERE/build}
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}

if [ "$1" = clean ]; then
    rm -rf "$SRC" "$BUILD" "$HERE/make.lapp" "$HERE/pack"
    exit 0
fi

# ---- Source ------------------------------------------------------------
if [ ! -d "$SRC" ]; then
    mkdir -p "$SRC"
    fetch_tar "https://ftp.gnu.org/gnu/make/make-$VERSION.tar.gz" \
        dd16fb1d67bfab79a72f5e8390735c49e3e8e70b4945a15ab1f81ddb78658fb3 "$SRC" --strip-components=1
    ( cd "$SRC" && git init -q && git config core.autocrlf false && git add -A && \
      git -c user.name=build -c user.email=build@localhost commit -qm "make $VERSION" )
fi
cd "$SRC"
# A folder that is not its own repository would be taken as a folder of
# the devkit's, and git apply would skip every path in it, saying nothing.
[ "$(git rev-parse --show-toplevel 2>/dev/null)" = "$(pwd -P)" ] || {
    echo "build.sh: $SRC is not a git repository: ./build.sh clean, then again" >&2; exit 1; }
if git apply --check "$HERE/leptos.patch" 2>/dev/null; then
    git apply "$HERE/leptos.patch"
elif ! git apply --reverse --check "$HERE/leptos.patch" 2>/dev/null; then
    echo "build.sh: leptos.patch applies neither way to $SRC: is it make $VERSION?" >&2
    exit 1
fi                                      # (else: already applied)

# ---- Build -------------------------------------------------------------
# --host: a triple that is not this machine's, so configure knows it is
# cross-compiling; "linux" for config.sub, which knows no LeptOS.
# -DPOSIX: make's own switch for a POSIX system (sigprocmask for its
# signals); configure doesn't set it.
# Found by configure: posix_spawn, which make prefers to fork and exec;
# mkfifo, so the jobserver (-j) is a FIFO, make 4.4's default; no pselect,
# so make waits for a job token with read() and SIGCHLD.
# All of it again for a new LeptOS (fresh): a new devkit brings functions
# (mkfifo, ttyname, ...) that change config.h.
# MAP: messages name source files, not where they are on this machine.
MAP="-ffile-prefix-map=$SRC/="
fresh make "$BUILD"
cd "$BUILD"
if [ ! -f Makefile ] || ! grep -q -e "$MAP" Makefile; then
    rm -f config.cache
    "$SRC/configure" --host=x86_64-leptos-linux-gnu --build="$("$SRC/build-aux/config.guess")" \
        CC="$DK/bin/leptos-cc" CPPFLAGS="-DPOSIX $MAP" \
        --prefix=/apps/make --disable-nls --without-guile
    make clean > /dev/null
fi
make -j"$(nproc)"

# ---- make.lapp -------------------------------------------------------------
cd "$HERE"
rm -rf pack
mkdir -p pack
strip -o pack/make "$BUILD/make"
if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
PACK_KEY=$KEY "$DK/bin/mkpack" make.lapp manifest.json bin/make=pack/make \
    share/doc/make/LICENSE=LICENSE
rm -rf pack
if [ -n "$KEY" ]; then
    echo "make.lapp: signed with $KEY"
else
    echo "make.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
fi
