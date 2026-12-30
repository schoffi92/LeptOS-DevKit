#!/bin/sh
# build-leptos.sh - pdfview.lapp, built on LeptOS itself (build.sh is for Linux
# and WSL, and says what is left out of MuPDF). Run by LeptOS's devkit, with
# MuPDF's source unpacked in upstream/ (ports/README.md).
# sources-leptos.txt names what MuPDF's Makefile compiles and embeds with
# build.sh's options ("make -n"), but for its two C++ files, which are not used.
set -e
. ../leptos.sh
rm -rf build pack pdfview.lapp
mkdir -p build/data pack
check_leptos_cc
U=$PWD/upstream
T=$U/thirdparty

# part NAME PATTERN option...: the sources that match PATTERN into build/NAME
part() {
    _name=$1
    sed -n "s|^$2.*\.c\$|upstream/&|p" sources-leptos.txt > "build/$_name.list"
    shift 2
    compile "$_name" "build/$_name.list" -O2 -w -DNDEBUG -include "$PWD/compat.h" -I"$U/include" "$@"
    archive "lib$_name.a" "$_name"
}
# Options that mupdf's headers read, too many for a command of 64 words.
for f in JS HTML_ENGINE HTML EPUB FB2 MD MOBI OFFICE TXT XPS SVG DOCX_OUTPUT BARCODE; do
    echo "#define FZ_ENABLE_$f 0"
done > build/options.h
part mupdf source/ -include "$PWD/build/options.h" -DTOFU -DTOFU_CJK_EXT -DHAVE_OBJCOPY -DMEMENTO_MUPDF_HACKS \
    -I"$T/brotli/c/include" -I"$T/freetype/include" -I"$U/scripts/freetype" -I"$T/libjpeg" \
    -I"$U/scripts/libjpeg" -I"$T/lcms2/include" -DHAVE_LCMS2MT -DLCMS2MT_PREFIX=lcms2mt_ -I"$T/zlib" \
    -I"$T/jbig2dec" -I"$T/openjpeg/src/lib/openjp2" -DOPJ_STATIC -DOPJ_HAVE_INTTYPES_H -DOPJ_HAVE_STDINT_H
for p in common dec enc; do             # apart: some names occur twice
    part brotli-$p thirdparty/brotli/c/$p/ -I"$T/brotli/c/include"
done
part freetype thirdparty/freetype/ -I"$T/freetype/include" -I"$U/scripts/freetype" \
    '-DFT_CONFIG_MODULES_H="slimftmodules.h"' '-DFT_CONFIG_OPTIONS_H="slimftoptions.h"' -DFT2_BUILD_LIBRARY
part libjpeg thirdparty/libjpeg/ -I"$T/libjpeg" -I"$U/scripts/libjpeg"
part lcms2 thirdparty/lcms2/ -I"$T/lcms2/include" -DHAVE_LCMS2MT -DLCMS2MT_PREFIX=lcms2mt_
part zlib thirdparty/zlib/ -I"$T/zlib" -DHAVE_UNISTD_H -DHAVE_STDARG_H
part jbig2dec thirdparty/jbig2dec/ -I"$T/jbig2dec" -DHAVE_STDINT_H '-DJBIG_EXTERNAL_MEMENTO_H="mupdf/memento.h"'
part openjpeg thirdparty/openjpeg/ -I"$T/openjpeg/src/lib/openjp2" -DOPJ_STATIC -DOPJ_HAVE_INTTYPES_H \
    -DOPJ_HAVE_STDINT_H -DMUTEX_pthread=0

# The fonts, as objects
leptos-cc -O2 -o build/binobj binobj.c
grep '^resources/' sources-leptos.txt > build/data.list
while read -r f; do
    (cd upstream && ../build/binobj "../build/data/$(basename "$f").o" "$f")
done < build/data.list
rm -f build/libdata.a
ar rcs build/libdata.a build/data/*.o

LIBS="build/libmupdf.a build/libdata.a build/libbrotli-enc.a build/libbrotli-dec.a build/libbrotli-common.a build/libfreetype.a build/liblibjpeg.a
    build/liblcms2.a build/libzlib.a build/libjbig2dec.a build/libopenjpeg.a"
leptos-cc -O2 -w -I"$U/include" -o build/pdfview pdfview.c engine.c sys.c $LIBS -lmgf -lgfx
if [ "$1" = tests ]; then               # test/drawtest.c: pages as pictures
    leptos-cc -O2 -w -I"$U/include" -I"$PWD" -o build/drawtest test/drawtest.c engine.c $LIBS
fi
strip -o pack/pdfview build/pdfview
for f in thirdparty/brotli/LICENSE thirdparty/freetype/LICENSE.TXT thirdparty/freetype/docs/FTL.TXT \
    thirdparty/jbig2dec/LICENSE thirdparty/lcms2/LICENSE thirdparty/libjpeg/README thirdparty/openjpeg/LICENSE \
    thirdparty/zlib/LICENSE resources/fonts/droid/NOTICE resources/fonts/urw/OFL.txt; do
    printf '======== %s ========\n\n' "$f"
    cat "upstream/$f"
    printf '\n\n'
done > pack/COPYING.parts
D=share/doc/pdfview
mkpack pdfview.lapp manifest.json bin/pdfview=pack/pdfview $D/COPYING=upstream/COPYING \
    $D/COPYING.parts=pack/COPYING.parts $D/LICENSE=LICENSE
rm -rf pack
