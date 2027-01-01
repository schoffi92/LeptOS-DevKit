#!/bin/sh
# build.sh - Dropbear SSH for LeptOS, as a daemon pack (dropbear.lapp): the
# server (a service, run by svcd) and the client tools, dbclient, scp,
# dropbearkey and dropbearconvert, in /apps/dropbear/bin once installed.
#
#   ./build.sh            fetch, patch, build: dropbear.lapp
#   ./build.sh clean      remove what it made
#
# Needs curl, git, bzip2, gcc, make and binutils: run it on Linux or in WSL.
# The pack is signed with $PACK_KEY (default ~/.config/leptos/pack.key) if
# that exists (docs/pack_keys.md).
set -e

VERSION=2026.95
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
SRC=$HERE/upstream
BUILD=$HERE/build
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}
JOBS=${JOBS:-6}
PROGRAMS="dropbear dbclient dropbearkey dropbearconvert scp"
MODE=$1

if [ "$MODE" = clean ]; then
    rm -rf "$SRC" "$BUILD" "$HERE/dropbear.lapp" "$HERE/pack"
    exit 0
fi

# ---- Source ------------------------------------------------------------
if [ ! -d "$SRC/.git" ]; then
    rm -rf "$SRC"
    mkdir -p "$SRC"
    fetch_tar "https://matt.ucc.asn.au/dropbear/releases/dropbear-$VERSION.tar.bz2" \
        931b8ed5e8f5493951af656bf0e52164e7cc49a073f8942fabb580472680ad36 "$SRC" --strip-components=1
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
# compat/: the headers LeptOS lacks (syslog.h, sys/un.h, netinet/ip.h).
# leptos.c (gethostname, initgroups, the stack) goes in LIBS.
# ac_cv_header_libgen_h=no: the libc has no basename, so Dropbear's own
# (compat.c) is used, and <libgen.h> would rename it to __xpg_basename.
rm -rf "$BUILD"
mkdir -p "$BUILD"
cd "$BUILD"
"$DK/bin/leptos-cc" -O2 -Wall -c "$HERE/leptos.c" -o leptos.o
"$SRC/configure" --host=x86_64-leptos-linux-gnu \
    --build="$("$SRC/src/config.guess")" \
    CC="$DK/bin/leptos-cc" CPPFLAGS="-I$HERE/compat -ffile-prefix-map=$SRC/=" LIBS="$BUILD/leptos.o" \
    ac_cv_header_libgen_h=no --prefix=/apps/dropbear \
    --enable-bundled-libtom --disable-zlib --disable-pam --disable-syslog \
    --disable-shadow --disable-lastlog --disable-utmp --disable-utmpx \
    --disable-wtmp --disable-wtmpx --disable-loginfunc --disable-pututline \
    --disable-pututxline --disable-harden > configure.log
cp "$HERE/localoptions.h" .
make -j"$JOBS" PROGRAMS="$PROGRAMS" > make.log

# ---- dropbear.lapp ---------------------------------------------------------
cd "$HERE"
rm -rf pack
mkdir -p pack
set --
for p in $PROGRAMS; do
    strip -o "pack/$p" "$BUILD/$p"
    set -- "$@" "bin/$p=pack/$p"
done
set -- "$@" "share/doc/dropbear/LICENSE=$SRC/LICENSE"
for a in "$@"; do
    grep -q "\"path\": \"${a%%=*}\"" manifest.json || {
        echo "build.sh: manifest.json does not list ${a%%=*}" >&2; exit 1; }
done
if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
PACK_KEY=$KEY "$DK/bin/mkpack" dropbear.lapp manifest.json "$@"
rm -rf pack
if [ -n "$KEY" ]; then
    echo "dropbear.lapp: signed with $KEY"
else
    echo "dropbear.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
fi
