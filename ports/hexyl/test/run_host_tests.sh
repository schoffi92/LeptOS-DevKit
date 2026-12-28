#!/bin/bash
# run_host_tests.sh - hexyl's own tests, on Linux or in WSL (../build.sh first),
# with the pack's own program on a C library that behaves as LeptOS's
# (ports/rust/test/shim).
HERE=$(cd "$(dirname "$0")/.." && pwd)
PROGRAM=hexyl
. "$HERE/../rust/test/program.sh"
check "version" "hexyl 0.17.0" "$($CLEAN "$OUT/hexyl" --version)"
check "a reader that leaves" 1 "$($CLEAN "$OUT/hexyl" "$P" | head -1 | wc -l)"
upstream CARGO_BIN_EXE_hexyl ""
finish
