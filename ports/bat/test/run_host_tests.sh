#!/bin/bash
# run_host_tests.sh - bat's own tests, on Linux or in WSL (../build.sh first),
# with the pack's own program on a C library that behaves as LeptOS's
# (ports/rust/test/shim).
HERE=$(cd "$(dirname "$0")/.." && pwd)
PROGRAM=bat
. "$HERE/../rust/test/program.sh"
check "version" "bat 0.27.0" "$($CLEAN "$OUT/bat" --version | cut -d' ' -f1,2)"
check "licenses of the syntaxes and themes" yes "$([ "$($CLEAN "$OUT/bat" --acknowledgements | grep -ci 'copyright')" -gt 20 ] && echo yes)"
check "a reader that leaves" 1 "$($CLEAN "$OUT/bat" --color=always "$P" "$HERE/LICENSE" 2>/dev/null | head -1 | wc -l)"
# LeptOS opens no folders as files, so it is the system that says it is one; the
# test left out below wants bat's own words.
check "a folder" "[bat error]: '/tmp': Is a directory (os error 21)" "$($CLEAN NO_COLOR=1 "$OUT/bat" /tmp 2>&1)"
TESTS=integration_tests
upstream CARGO_BIN_EXE_bat "--no-default-features --features application" --skip bat_error_respects_no_color
finish
