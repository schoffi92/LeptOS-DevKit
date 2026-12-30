#!/bin/sh
# build-leptos.sh [vncd | vncview] - vncd.lapp or vncview.lapp, built on
# LeptOS itself (build.sh is for Linux and WSL, and says what the options are
# for). Run by LeptOS's devkit, with LibVNCServer's source unpacked in upstream/
# and patched (ports/README.md): here for the server, and in ../vncview, which
# is there because the devkit makes one pack in a folder, for the viewer.
# rfbconfig-leptos.h is what CMake writes (ports/mk-leptos.sh).
set -e
. ../leptos.sh
NAME=${1:-vncd}
V=$PWD/../vnc
U=$PWD/upstream
rm -rf build pack $NAME.lapp
mkdir -p build/include/rfb pack
check_leptos_cc
cp "$V/rfbconfig-leptos.h" build/include/rfb/rfbconfig.h

case $NAME in
vncd)
    L=libvncserver
    FILES="common/vncauth libvncserver/auth libvncserver/cargs libvncserver/corre libvncserver/cursor
        libvncserver/cutpaste libvncserver/draw libvncserver/font libvncserver/hextile libvncserver/httpd
        libvncserver/main libvncserver/rfbregion libvncserver/rfbserver libvncserver/rfbssl_none
        libvncserver/rre libvncserver/scale libvncserver/selbox libvncserver/sockets
        libvncserver/stats libvncserver/tight libvncserver/translate libvncserver/ultra
        libvncserver/zlib libvncserver/zrle libvncserver/zrleoutstream libvncserver/zrlepalettehelper" ;;
vncview)
    L=libvncclient
    FILES="libvncclient/cursor libvncclient/listen libvncclient/rfbclient libvncclient/sockets
        libvncclient/tls_none libvncclient/vncviewer" ;;
*)
    echo "build-leptos.sh: $NAME: vncd or vncview" >&2; exit 1 ;;
esac
for f in $FILES; do echo "upstream/src/$f.c"; done > build/lib.list
for f in crypto_included d3des minilzo sha1 sockets turbojpeg_shim; do
    echo "upstream/src/common/$f.c"
done > build/common.list
set -- -O2 -w -I"$V/compat" -I"$U/include" -I"$PWD/build/include" -I"$U/src/libvncserver" \
    -I"$U/src/libvncclient" -I"$U/src/common" -DLIBVNCSERVER_HAVE_LIBJPEG -DLIBVNCSERVER_HAVE_LIBZ
compile common build/common.list "$@"       # apart: sockets.c is another sockets.c
compile lib build/lib.list "$@"
archive libcommon.a common
archive $L.a lib

set -- -O2 -w -I"$V/compat" -I"$U/include" -I"$PWD/build/include"
case $NAME in
vncd)
    # LeptOS's libc has no fchmod. Only a function that is not used here wants it.
    echo 'int fchmod(int fd, unsigned mode) { (void)fd, (void)mode; return -1; }' > build/fchmod.c
    leptos-cc "$@" -o build/vncd build/fchmod.c "$V/vncd.c" "$V/keys.c" "$V/sys.c" "$V/passwd.c" \
        build/$L.a build/libcommon.a -ljpeg -lz -ldaemon
    leptos-cc "$@" -o build/vncpasswd build/fchmod.c "$V/vncpasswd.c" "$V/sys.c" "$V/passwd.c" \
        build/$L.a build/libcommon.a -ljpeg -lz
    strip -o pack/vncpasswd build/vncpasswd
    set -- bin/vncpasswd=pack/vncpasswd ;;
vncview)
    leptos-cc "$@" -o build/vncview "$V/vncview.c" "$V/ssh.c" "$V/keys.c" "$V/sys.c" "$V/passwd.c" \
        build/$L.a build/libcommon.a -lmgf -lgfx -ljpeg -lz
    set -- ;;
esac
strip -o pack/$NAME build/$NAME
mkpack $NAME.lapp "$V/$NAME.json" bin/$NAME=pack/$NAME "$@" share/doc/$NAME/COPYING=upstream/COPYING
rm -rf pack
