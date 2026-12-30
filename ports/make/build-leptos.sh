#!/bin/sh
# build-leptos.sh - make.lapp, built on LeptOS itself (build.sh is for Linux
# and WSL). Run by LeptOS's devkit, with make's source unpacked in upstream/
# and patched (ports/README.md). There is no make yet to build make with, so
# everything is compiled in one go, with the config.h that configure would make.
set -e
P=${PREFIX:-/apps/make}                # LeptOS's devkit install --system: /usr/local
rm -rf build pack make.lapp
mkdir -p build/src build/lib pack
cp config-leptos.h build/src/config.h
cp upstream/lib/glob.in.h build/lib/glob.h
cp upstream/lib/fnmatch.in.h build/lib/fnmatch.h

S=upstream/src
L=upstream/lib
FILES="$L/concat-filename.c $L/findprog-in.c $L/fnmatch.c $L/getloadavg.c $L/glob.c"
for f in ar arscan commands default dir expand file function getopt getopt1 \
         guile hash implicit job load loadapi main misc output posixos read \
         remake remote-stub rule shuffle signame strcache variable version vpath; do
    FILES="$FILES $S/$f.c"
done
# --export-dynamic: loaded objects ("load") call make's gmk_ functions.
leptos-cc -O2 -w -DHAVE_CONFIG_H -DPOSIX -Ibuild/src -I$S -Ibuild/lib -I$L \
    -DLIBDIR="\"$P/lib\"" -DLOCALEDIR="\"$P/share/locale\"" \
    -DINCLUDEDIR="\"$P/include\"" \
    -Wl,--export-dynamic -o build/make $FILES

strip -o pack/make build/make
mkpack make.lapp manifest.json bin/make=pack/make share/doc/make/LICENSE=LICENSE
rm -rf pack
