#!/bin/sh
# build.sh - VNC for LeptOS, as two packs:
#   vncd.lapp      a VNC server for the screen of this LeptOS (a service, run
#                  by svcd) and vncpasswd, which sets its password
#   vncview.lapp   a VNC viewer (an app with a window)
# Both are LeptOS programs of this port on LibVNCServer's two libraries.
#
#   ./build.sh            fetch, patch, build: both packs
#   ./build.sh clean      remove what it made
#
# Needs curl, git, gcc, cmake, make and binutils: run it on Linux or in WSL.
# The packs are signed with $PACK_KEY (default ~/.config/leptos/pack.key) if
# that exists (docs/pack_keys.md).
set -e

# LibVNCServer's own advice (SECURITY.md): security fixes go to master, not
# to releases. 0.9.15, the newest release, lacks those of 2026.
COMMIT=96087d746f58a1e1f5bc2d000424ea77019357ae
SHA256=c632e3265815eb7313628281b698c9ffb1457846df64cfeaab4eac5d2f899d1f
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
SRC=$HERE/upstream
BUILD=$HERE/build
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}
JOBS=${JOBS:-6}

if [ "$1" = clean ]; then
    rm -rf "$SRC" "$BUILD" "$HERE/vncd.lapp" "$HERE/vncview.lapp"
    exit 0
fi

# ---- Source ------------------------------------------------------------
if [ ! -d "$SRC/.git" ]; then
    rm -rf "$SRC"
    mkdir -p "$SRC"
    curl -fsSL -o "$SRC/src.tgz" \
        "https://github.com/LibVNC/libvncserver/archive/$COMMIT.tar.gz"
    echo "$SHA256  $SRC/src.tgz" | sha256sum -c - >/dev/null || {
        echo "build.sh: the download is not the expected file" >&2
        rm -rf "$SRC"; exit 1; }
    tar -xzf "$SRC/src.tgz" -C "$SRC" --strip-components=1
    rm "$SRC/src.tgz"
    git -C "$SRC" init -q
    git -C "$SRC" config core.autocrlf false
    git -C "$SRC" config core.fileMode false
    git -C "$SRC" add -A
    git -C "$SRC" -c user.name=build -c user.email=build@localhost commit -q -m pristine
fi
cd "$SRC"
if git apply --check "$HERE/leptos.patch" 2>/dev/null; then
    git apply "$HERE/leptos.patch"
elif ! git apply --reverse --check "$HERE/leptos.patch" 2>/dev/null; then
    echo "build.sh: leptos.patch applies neither way to $SRC: is it $COMMIT?" >&2
    exit 1
fi                                      # (else: already applied)

# ---- The libraries -----------------------------------------------------
# No TLS (LeptOS's libtls has no server side and no headers for it), so
# passwords use the bundled DES. compat/: headers that LeptOS lacks.
fresh vnc "$BUILD"
if [ ! -f "$BUILD/lib/Makefile" ]; then
    mkdir -p "$BUILD/lib"
    cmake -S "$SRC" -B "$BUILD/lib" -DCMAKE_TOOLCHAIN_FILE="$DK/cmake/leptos.cmake" \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS="-I$HERE/compat" \
        -DBUILD_SHARED_LIBS=OFF -DWITH_EXAMPLES=OFF -DWITH_TESTS=OFF \
        -DWITH_GNUTLS=OFF -DWITH_OPENSSL=OFF -DWITH_GCRYPT=OFF -DWITH_SASL=OFF \
        -DWITH_SYSTEMD=OFF -DWITH_LZO=OFF -DWITH_PNG=OFF -DWITH_SDL=OFF \
        -DWITH_GTK=OFF -DWITH_QT=OFF -DWITH_FFMPEG=OFF -DWITH_XCB=OFF \
        -DWITH_LIBSSHTUNNEL=OFF -DWITH_IPv6=OFF -DWITH_WEBSOCKETS=OFF \
        -DWITH_TIGHTVNC_FILETRANSFER=OFF -DWITH_THREADS=ON > "$BUILD/cmake.log"
fi
make -C "$BUILD/lib" -j"$JOBS" vncserver vncclient > "$BUILD/make.log"
[ "$1" = libs ] && exit 0

# ---- The programs --------------------------------------------------------
CC=$DK/bin/leptos-cc
CFLAGS="-O2 -g -Wall -Wextra -Wno-unused-parameter -I$HERE/compat -I$SRC/include -I$BUILD/lib/include"
cd "$BUILD"
# leptos-cc's own libraries come after these: z, jpeg, mgf, gfx, daemon, c.
$CC $CFLAGS -o vncd "$HERE/vncd.c" "$HERE/keys.c" "$HERE/sys.c" "$HERE/passwd.c" \
    lib/libvncserver.a -ljpeg -lz -ldaemon
$CC $CFLAGS -o vncpasswd "$HERE/vncpasswd.c" "$HERE/sys.c" "$HERE/passwd.c" \
    lib/libvncserver.a -ljpeg -lz
$CC $CFLAGS -o vncview "$HERE/vncview.c" "$HERE/ssh.c" "$HERE/keys.c" "$HERE/sys.c" "$HERE/passwd.c" \
    lib/libvncclient.a -lmgf -lgfx -ljpeg -lz

# ---- The packs -------------------------------------------------------------
if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
pack() {                                # pack NAME file=from ...
    name=$1; shift
    for a in "$@"; do
        grep -q "\"path\": \"${a%%=*}\"" "$HERE/$name.json" || {
            echo "build.sh: $name.json does not list ${a%%=*}" >&2; exit 1; }
    done
    PACK_KEY=$KEY "$DK/bin/mkpack" "$HERE/$name.lapp" "$HERE/$name.json" "$@"
    if [ -n "$KEY" ]; then
        echo "$name.lapp: signed with $KEY"
    else
        echo "$name.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
    fi
}
for p in vncd vncpasswd vncview; do strip -o $p.stripped $p; done
pack vncd bin/vncd=vncd.stripped bin/vncpasswd=vncpasswd.stripped \
    "share/doc/vncd/COPYING=$SRC/COPYING"
pack vncview bin/vncview=vncview.stripped "share/doc/vncview/COPYING=$SRC/COPYING"
