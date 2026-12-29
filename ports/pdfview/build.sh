#!/bin/sh
# build.sh - a PDF reader for LeptOS, as a pack (pdfview.lapp): a program of
# this port on MuPDF, which reads and draws the files.
#
#   ./build.sh            fetch, build: pdfview.lapp
#   ./build.sh tests      the same, and what test/run_host_tests.sh needs
#   ./build.sh clean      remove what it made
#
# Needs curl, gcc, make and binutils: run it on Linux or in WSL. The download
# is 69 MB. The pack is signed with $PACK_KEY (default ~/.config/leptos/pack.key)
# if that exists (docs/pack_keys.md).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
NAME=pdfview
VERSION=1.28.7
URL=https://mupdf.com/downloads/archive/mupdf-$VERSION-source.tar.gz
SHA256=4052527c5064dc15033f8c2d842665afd409be520c9f52945ef703e5dec9d3ea
. "$HERE/../port.sh"
TESTS=; [ "$1" != tests ] || TESTS=1

# Only PDF, and only to read: no JavaScript, no e-books or office files, no
# text recognition. The fonts for files that do not bring theirs: the 14 of
# PDF, and one for Chinese, Japanese and Korean; not Noto (38 MB).
OPTS="build=release html=no xps=no svg=no mujs=no extract=no tofu=yes tofu_cjk_ext=yes
    USE_SYSTEM_LIBS=no HAVE_X11=no HAVE_GLUT=no HAVE_CURL=no HAVE_LIBCRYPTO=no HAVE_OBJCOPY=yes HAVE_PTHREAD=no"

# What the C++ files are for is left out: an empty one stands for each.
no_cxx() {      # FILE CC
    echo 'typedef int nothing_here;' > "$T/nothing.c"
    printf '#!/bin/sh\nwhile [ $# -gt 0 ]; do case $1 in -o) o=$2; shift;; esac; shift; done\nexec "%s" -c -o "$o" "%s"\n' "$2" "$T/nothing.c" > "$1"
    chmod +x "$1"
}

libraries() {   # OUT CC
    no_cxx "$T/cxx-$1" "$2"
    log "make-$1" make -C src -j "$JOBS" OS=LeptOS $OPTS OUT="$1" CC="$2" CXX="$T/cxx-$1" \
        AR=ar RANLIB=ranlib LD=ld XCFLAGS="$3" libs
}

build() {
    CC=$T/dk/bin/leptos-cc
    cp "$HERE"/*.[ch] .
    mkdir test; cp "$HERE/test/drawtest.c" test/
    W="-O2 -Wall -Wextra -Wno-clobbered -Isrc/include"
    [ -z "$TESTS" ] || libraries pc gcc & pc=$!
    libraries leptos "$CC" "-include $T/compat.h"
    "$CC" $W -o pdfview pdfview.c engine.c sys.c src/leptos/libmupdf.a src/leptos/libmupdf-third.a -lmgf -lgfx
    mkdir -p pack/bin pack/share/doc/pdfview
    strip -o pack/bin/pdfview pdfview
    cp src/COPYING "$HERE/LICENSE" pack/share/doc/pdfview/
    (cd src; for f in thirdparty/brotli/LICENSE thirdparty/freetype/LICENSE.TXT thirdparty/freetype/docs/FTL.TXT \
        thirdparty/jbig2dec/LICENSE thirdparty/lcms2/LICENSE thirdparty/libjpeg/README thirdparty/openjpeg/LICENSE \
        thirdparty/zlib/LICENSE resources/fonts/droid/NOTICE resources/fonts/urw/OFL.txt; do
        printf '======== %s ========\n\n' "$f"; cat "$f"; printf '\n\n'
    done) > pack/share/doc/pdfview/COPYING.parts
    [ -n "$TESTS" ] || return 0
    wait $pc
    mkdir -p "$HERE/build/test"
    "$CC" $W -o "$HERE/build/test/drawtest" test/drawtest.c engine.c src/leptos/libmupdf.a src/leptos/libmupdf-third.a
    gcc $W -g -fsanitize=address,undefined -o "$HERE/build/test/drawtest-pc" test/drawtest.c engine.c \
        src/pc/libmupdf.a src/pc/libmupdf-third.a -lm -lpthread
}
port_main "$@"
