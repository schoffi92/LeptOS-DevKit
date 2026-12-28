#!/bin/sh
# build-leptos.sh - qjs.lapp, built on LeptOS itself (build.sh is for Linux
# and WSL). Run by LeptOS's devkit, with QuickJS's source unpacked in
# upstream/ and patched (ports/README.md). What CMakeLists.txt compiles for
# qjs, without CMake.
set -e
rm -rf build pack qjs.lapp
mkdir -p build pack
FILES="quickjs-mgf.c"
for f in quickjs dtoa libregexp libunicode quickjs-libc qjs gen/repl gen/standalone; do
    FILES="$FILES upstream/$f.c"
done
leptos-cc -O2 -w -D_GNU_SOURCE -DQUICKJS_NG_BUILD -DQJS_HAVE_MGF \
    -I. -Iupstream -o build/qjs $FILES -lmgf -lgfx -lm

strip -o pack/qjs build/qjs
mkpack qjs.lapp manifest.json bin/qjs=pack/qjs share/qjs/examples/notes.js=examples/notes.js \
    share/doc/qjs/LICENSE=LICENSE
rm -rf pack
