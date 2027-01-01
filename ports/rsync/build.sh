#!/bin/sh
# build.sh - rsync for LeptOS, as a pack (rsync.lapp): /apps/rsync/bin/rsync
# once installed.
#
#   ./build.sh            fetch, patch, build: rsync.lapp
#   ./build.sh clean      remove what it made
#
# Needs curl, git, gcc, make, awk and binutils: run it on Linux or in WSL. The
# pack is signed with $PACK_KEY (default ~/.config/leptos/pack.key) if that
# exists (docs/pack_keys.md).
set -e

VERSION=3.5.2
# Of the release signed by Zen Dodd, C0E1 0545 0570 4F75 7D92 5AB2 6A64 E8AA
# 2EFB CF5D, the key named on rsync.samba.org/download.html.
SHA256=a10d591825251e070f74c98df3daad195def4ed81b4a2de16169026aea33f6c8
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
SRC=$HERE/upstream
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}
JOBS=${JOBS:-6}

if [ "$1" = clean ]; then
    rm -rf "$SRC" "$HERE/build" "$HERE/rsync.lapp"
    exit 0
fi

# All of it on the system's own disk: configure starts the compiler some
# hundred times, which is slow from a Windows drive in WSL.
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# ---- Source ------------------------------------------------------------
if [ ! -d "$SRC/.git" ]; then
    mkdir -p "$SRC"
    find "$SRC" -mindepth 1 -delete
    curl -fsSL -o "$T/rsync.tar.gz" "https://download.samba.org/pub/rsync/src/rsync-$VERSION.tar.gz"
    echo "$SHA256  $T/rsync.tar.gz" | sha256sum -c --quiet
    tar -xzf "$T/rsync.tar.gz" -C "$SRC" --strip-components=1
    git -C "$SRC" init -q
    git -C "$SRC" config core.autocrlf false
    git -C "$SRC" add -A -f        # (rsync's own .gitignore names files of the release)
    git -C "$SRC" -c user.name=build -c user.email=build@localhost commit -q -m pristine
fi
mkdir "$T/src" "$T/b" "$T/dk"
git -C "$SRC" archive HEAD | tar -xf - -C "$T/src"
chmod +x $(grep -rlI -m1 '^#!' "$T/src")        # git loses this on a Windows drive
(cd "$T/src" && git init -q && git apply "$HERE/leptos.patch" && rm -rf .git)
if [ "$1" = source ]; then      # for test/run_host_tests.sh: only that
    cp -r "$T/src" "$2"
    exit 0
fi

# ---- Build -------------------------------------------------------------
# -U__linux__: the compiler is Linux's and says so, the system is not.
# utimensat takes AT_FDCWD, which the patch leaves out: utimes does (times
# are whole seconds here anyway). fchmod and chroot are only stubs.
(cd "$DK" && tar -cf - --exclude=include/c++ bin include lib/pkgconfig lib/*.so* $(ls lib/*.a lib/*.o 2>/dev/null)) | tar -xf - -C "$T/dk"
cp -r "$HERE/compat" "$HERE/leptos.c" "$T/"
CC=$T/dk/bin/leptos-cc
cd "$T/b"
keep() { rm -rf "$HERE/build"; mkdir -p "$HERE/build"; cp config.log config.h ./*.log rsync "$HERE/build/" 2>/dev/null || true; }
"$CC" -O2 -Wall -c "$T/leptos.c" -o leptos.o
"$T/src/configure" --host=x86_64-leptos-linux-gnu --build=x86_64-pc-linux-gnu \
    CC="$CC" CPPFLAGS="-DRSYNC_LEPTOS -U__linux__ -Ulinux -U__gnu_linux__ -I$T/compat" \
    LIBS="$T/b/leptos.o" --prefix=/apps/rsync \
    --with-rsh=/apps/dropbear/bin/dbclient \
    --with-included-popt --with-included-zlib --disable-openssl \
    --disable-xxhash --disable-zstd --disable-lz4 --disable-idn --disable-ipv6 \
    --disable-acl-support --disable-xattr-support --disable-roll-simd \
    --disable-md5-asm --disable-md2man --disable-debug \
    ac_cv_func_utimensat=no ac_cv_func_fchmod=no ac_cv_func_chroot=no rsync_cv_HAVE_DIRFD=no \
    > configure.log 2>&1 || { keep; tail -5 configure.log; exit 1; }
make -j"$JOBS" rsync > make.log 2>&1 || { keep; grep -E 'error|undefined' make.log; exit 1; }
keep

# ---- rsync.lapp --------------------------------------------------------
strip -o "$T/rsync" rsync
if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
cd "$HERE"
PACK_KEY=$KEY "$DK/bin/mkpack" rsync.lapp manifest.json \
    "bin/rsync=$T/rsync" "share/doc/rsync/LICENSE=LICENSE"
if [ -n "$KEY" ]; then echo "rsync.lapp: signed with $KEY"
else echo "rsync.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
fi
