#!/bin/sh
# run_tests.sh - test the qjs:mgf binding on this machine (Linux or WSL):
# qjs built for Linux with quickjs-mgf.c and a stand-in libmgf
# (mock_mgf.c), under AddressSanitizer and UBSan, with QuickJS's own
# assertions on (at exit, any JS value the binding leaked fails one).
#
#   test/run_tests.sh          after ../build.sh has fetched and patched upstream
set -e

HERE=$(cd "$(dirname "$0")" && pwd)
PORT=$(cd "$HERE/.." && pwd)
DK=$(cd "$PORT/../.." && pwd)
SRC=$PORT/upstream
OUT=${TMPDIR:-/tmp}/qjs-mgf-test
[ -f "$SRC/quickjs.c" ] || { echo "run_tests.sh: run ../build.sh first (it fetches upstream)" >&2; exit 1; }

rm -rf "$OUT"
mkdir -p "$OUT/inc"
cp "$DK/include/mgf.h" "$OUT/inc/"          # MGF's header only, not LeptOS's libc

CFLAGS="-g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -D_GNU_SOURCE -funsigned-char -w"
for s in dtoa libregexp libunicode quickjs quickjs-libc gen/repl gen/standalone; do
    gcc $CFLAGS -I "$SRC" -c "$SRC/$s.c" -o "$OUT/$(basename "$s").o"
done
gcc $CFLAGS -DQJS_HAVE_MGF -I "$SRC" -I "$PORT" -c "$SRC/qjs.c" -o "$OUT/qjs.o"
gcc $CFLAGS -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers \
    -I "$OUT/inc" -I "$SRC" -c "$PORT/quickjs-mgf.c" -o "$OUT/quickjs-mgf.o"
gcc $CFLAGS -I "$OUT/inc" -c "$HERE/mock_mgf.c" -o "$OUT/mock_mgf.o"
gcc -fsanitize=address,undefined -o "$OUT/qjs" "$OUT"/*.o -lm -lpthread -ldl

ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
    "$OUT/qjs" "$HERE/mgf_test.js"
