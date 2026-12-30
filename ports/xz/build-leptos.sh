#!/bin/sh
# build-leptos.sh - xz.lapp, built on LeptOS itself (build.sh is for Linux
# and WSL). Run by LeptOS's devkit, with XZ Utils' source unpacked in
# upstream/ and patched (ports/README.md). config-leptos.h is configure's
# config.h, without what TinyCC cannot compile (ports/mk-leptos.sh).
set -e
. ../leptos.sh
rm -rf build pack xz.lapp
mkdir -p build/gen pack
check_leptos_cc
cp config-leptos.h build/gen/config.h
C=$PWD/upstream/src/common
L=$PWD/upstream/src/liblzma

{
    for f in physmem cgroup cpucores; do echo "upstream/src/common/tuklib_$f.c"; done
    for f in upstream/src/liblzma/common/*.c upstream/src/liblzma/lz/*.c \
             upstream/src/liblzma/delta/*.c upstream/src/liblzma/simple/*.c; do echo "$f"; done
    for f in check crc32_fast crc64_fast sha256; do echo "upstream/src/liblzma/check/$f.c"; done
    for f in upstream/src/liblzma/lzma/*.c upstream/src/liblzma/rangecoder/*.c; do
        case $f in *_tablegen.c) ;; *) echo "$f" ;; esac    # they make tables that are there
    done
} > build/lzma.list
compile lzma build/lzma.list -O2 -w -DHAVE_CONFIG_H -DTUKLIB_SYMBOL_PREFIX=lzma_ -I"$PWD/build/gen" \
    -I"$L/api" -I"$L/common" -I"$L/check" -I"$L/lz" -I"$L/rangecoder" -I"$L/lzma" -I"$L/delta" -I"$L/simple" -I"$C"
archive liblzma.a lzma

{
    for f in upstream/src/xz/*.c; do echo "$f"; done
    for f in exit mbstr_fw mbstr_nonprint mbstr_width mbstr_wrap open_stdxxx progname; do
        echo "upstream/src/common/tuklib_$f.c"
    done
    echo leptos.c
} > build/xz.list
compile xz build/xz.list -O2 -w -DHAVE_CONFIG_H -DLOCALEDIR="\"/apps/xz/share/locale\"" \
    -I"$PWD/build/gen" -I"$C" -I"$L/api"
archive libxz.a xz
leptos-cc -o build/xz-program build/xz/main.o build/xz/leptos.o build/libxz.a build/liblzma.a
strip -o pack/xz build/xz-program
mkpack xz.lapp manifest.json bin/xz=pack/xz share/doc/xz/LICENSE=LICENSE
rm -rf pack
