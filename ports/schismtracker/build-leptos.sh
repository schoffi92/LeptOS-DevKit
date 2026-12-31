#!/bin/sh
# build-leptos.sh - schism.lapp, built on LeptOS itself (build.sh is for Linux
# and WSL). Run by LeptOS's devkit, with Schism Tracker's source unpacked in
# upstream/ (ports/README.md). config-leptos.h is configure's build-config.h
# (ports/mk-leptos.sh); the help texts and the font are in the release as C.
set -e
. ../leptos.sh
rm -rf build pack schism.lapp
mkdir -p build/gen build/utf8proc pack
check_leptos_cc
cp config-leptos.h build/gen/build-config.h
U=$PWD/upstream

# The library for Unicode names, as in build.sh: small, and in the program.
curl -fsSL -o build/utf8proc.tar.gz https://github.com/JuliaStrings/utf8proc/releases/download/v2.12.0/utf8proc-2.12.0.tar.gz
[ "$(sha256sum build/utf8proc.tar.gz | cut -d ' ' -f 1)" = a393fbef160835fb315bc3e91ba8d86f7a73a7cec9e6198b6c60b848b498bfeb ] || {
    echo "build-leptos.sh: utf8proc: not the file it was" >&2; exit 1; }
tar xzf build/utf8proc.tar.gz -C build/utf8proc --strip-components=1
leptos-cc -O2 -w -DUTF8PROC_STATIC -c -o build/utf8proc.o build/utf8proc/utf8proc.c

# Two lists: some names are in schism/ and in sys/.
grep '^sys/.*\.c$' sources-leptos.txt | sed 's|^|upstream/|' > build/sys.list
grep '\.c$' sources-leptos.txt | grep -v '^sys/' | sed 's|^|upstream/|' > build/main.list
for l in sys main; do
    compile $l build/$l.list -O2 -w -DHAVE_CONFIG_H -D_REENTRANT -DUTF8PROC_STATIC \
        -I"$PWD/build/gen" -I"$U/include" -I"$U" -I"$PWD/build/utf8proc" $(pkg-config --cflags sdl2)
    sed "s|.*/|build/$l/|; s|\.c\$|.o|" build/$l/list
done > build/objects
leptos-cc -o build/schismtracker @build/objects build/utf8proc.o $(pkg-config --libs sdl2) -lm
strip -o pack/schismtracker build/schismtracker
mkpack schism.lapp manifest.json bin/schismtracker=pack/schismtracker \
    share/doc/schism/COPYING=upstream/COPYING share/doc/schism/LICENSE.utf8proc=build/utf8proc/LICENSE.md
rm -rf pack
