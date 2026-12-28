#!/bin/bash
# build.sh OUTDIR - the test shim: OUTDIR/libc.so.2. It may export only what
# LeptOS's libc.so has.
set -e
cd "$(dirname "$0")"
DK=$(cd ../../../.. && pwd) O=$1
mkdir -p "$O"
"$DK/bin/leptos-cc" -O2 -fPIC -fno-builtin -c front.c -o "$O/front.o"
gcc -O2 -Wall -fPIC -c back.c -o "$O/back.o"
gcc -shared -o "$O/libc.so.2" "$O/front.o" "$O/back.o" -Wl,-soname,libc.so.2 -Wl,--no-as-needed -lpthread -ldl -lm
nm -D --defined-only "$O/libc.so.2" | awk '{print $3}' | grep -vE '^([hl]_|_init$|_fini$|_edata$|_end$|__bss_start$)' |
    sort > "$O/exports"
nm -D --defined-only "$DK/lib/libc.so" | awk '{print $3}' | sort | comm -23 "$O/exports" - > "$O/extra"
[ ! -s "$O/extra" ] || { echo "the shim has what LeptOS's libc.so has not:" >&2; cat "$O/extra" >&2; exit 1; }
