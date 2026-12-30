#!/bin/sh
# build-leptos.sh - nasm.lapp, built on LeptOS itself (build.sh is for Linux
# and WSL). Run by LeptOS's devkit, with NASM's source unpacked in upstream/
# and patched (ports/README.md). config-leptos.h is configure's config.h
# (ports/mk-leptos.sh); the tables of instructions are in the release.
set -e
. ../leptos.sh
rm -rf build pack nasm.lapp
mkdir -p build/gen/config pack
check_leptos_cc
cp config-leptos.h build/gen/config/config.h
U=$PWD/upstream

for d in asm common disasm macros nasmlib output stdlib x86; do
    for f in upstream/$d/*.c; do echo "$f"; done
done > build/nasm.list
compile nasm build/nasm.list -O2 -w -DHAVE_CONFIG_H -I"$U" -I"$PWD/build/gen" \
    -I"$U/include" -I"$U/x86" -I"$U/asm" -I"$U/disasm" -I"$U/output"
archive libnasm.a nasm
leptos-cc -c -o build/leptos.o leptos.c
for p in nasm ndisasm; do
    leptos-cc -o build/$p-program build/nasm/$p.o build/leptos.o build/libnasm.a
    strip -o pack/$p build/$p-program
done
mkpack nasm.lapp manifest.json bin/nasm=pack/nasm bin/ndisasm=pack/ndisasm share/doc/nasm/LICENSE=LICENSE
rm -rf pack
