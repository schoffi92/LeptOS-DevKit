#!/bin/sh
# run_unwind_test.sh - test the LeptOS change to libunwind on this machine
# (Linux or WSL), as LeptOS can't run here: libunwind built for Linux with
# -D__LeptOS__ (so it finds the unwind tables through __ehdr_start, not
# dl_iterate_phdr), in a program linked as LeptOS's are (no PIE, text at
# 0x400000, separate code). Run ../build.sh first (it fetches the sources).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
U=$HERE/../upstream/libunwind
OUT=${TMPDIR:-/tmp}/leptos-unwind-test
rm -rf "$OUT"; mkdir -p "$OUT"
F="-O2 -g -fno-pie -D__LeptOS__ -D_LIBUNWIND_IS_NATIVE_ONLY -I $U/include -funwind-tables"
for s in libunwind.cpp; do g++ $F -std=c++11 -fno-exceptions -fno-rtti -c "$U/src/$s" -o "$OUT/${s%.*}.o"; done
for s in UnwindLevel1.c UnwindLevel1-gcc-ext.c Unwind-sjlj.c; do gcc $F -std=c99 -c "$U/src/$s" -o "$OUT/${s%.*}.o"; done
for s in UnwindRegistersRestore.S UnwindRegistersSave.S; do gcc $F -c "$U/src/$s" -o "$OUT/${s%.*}.o"; done
g++ -O1 -fno-pie -c "$HERE/unwind_host.cpp" -o "$OUT/test.o"
# Ours first: libgcc's unwinder is then never pulled in.
g++ -no-pie -static-libstdc++ -static-libgcc -pthread \
    -Wl,-z,separate-code -Wl,-Ttext-segment=0x400000 -Wl,--eh-frame-hdr \
    -Wl,--trace-symbol=_Unwind_RaiseException -Wl,--trace-symbol=__ehdr_start \
    -o "$OUT/unwind_host" "$OUT/test.o" "$OUT"/libunwind.o "$OUT"/Unwind*.o
"$OUT/unwind_host"
