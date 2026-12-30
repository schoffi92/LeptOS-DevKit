#!/bin/sh
# build-leptos.sh - nano.lapp, built on LeptOS itself (build.sh is for Linux
# and WSL). Run by LeptOS's devkit, with nano's source unpacked in upstream/
# and patched, and ncurses installed (ports/README.md).
# config-leptos.h is what nano needs of configure's config.h
# (ports/mk-leptos.sh). gnulib, in upstream/lib, is not used: LeptOS's libc
# has what nano wants of it, getline under the name __getline.
set -e
. ../leptos.sh
P=${PREFIX:-/apps/nano}                # LeptOS's devkit install --system: /usr/local
rm -rf build pack nano.lapp
mkdir -p build/gen pack
check_leptos_cc
NC=$(where ncurses)

cp config-leptos.h build/gen/config.h
echo '#define REVISION "GNU nano "VERSION' > build/gen/revision.h
for f in browser chars color cut files global help history move nano prompt rcfile search text utils winio; do
    echo "upstream/src/$f.c"
done > build/nano.list
echo leptos.c >> build/nano.list
compile nano build/nano.list -O2 -w -DHAVE_CONFIG_H -Dgetline=__getline -DNCURSES_STATIC -DSYSCONFDIR="\"$P/etc\"" \
    -DPKGDATADIR="\"$P/share/nano\"" -I"$PWD/build/gen" -I"$PWD/upstream/src" \
    -I$NC/include/ncursesw -I$NC/include
archive libnano.a nano
leptos-cc -o build/nano-program build/nano/nano.o build/nano/leptos.o build/libnano.a $NC/lib/libncursesw.a

sed "s|/apps/nano/|$P/|g" nanorc > build/nanorc
strip -o pack/nano build/nano-program
# The syntax files are linked to a short name: a command line has little room.
ln -s ../upstream/syntax pack/s
set --
for f in pack/s/*.nanorc; do
    set -- "$@" "share/nano/${f##*/}=$f"
done
mkpack nano.lapp manifest.json bin/nano=pack/nano etc/nanorc=build/nanorc share/doc/nano/COPYING=upstream/COPYING "$@"
rm -rf pack
