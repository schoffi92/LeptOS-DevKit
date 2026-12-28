#!/bin/bash
# run_leptos_tests.sh - hexyl with LeptOS's own C library, in the simulator on
# Linux or WSL (../build.sh first).
HERE=$(cd "$(dirname "$0")/.." && pwd)
PROGRAM=hexyl
. "$HERE/../rust/test/simulator.sh"
printf 'Hello, LeptOS!\n\0\377\001 end of it' > "$ROOT/tmp/f"
head -c 300000 /dev/urandom > "$ROOT/tmp/big"
simulate <<'S'
cd /tmp
echo "== version"; $R --version
echo "== plain"; $R --color never --border ascii f | cat
echo "== colors"; $R f
echo "== stdin"; cat f | $R --color never --border none -n 5 | cat
echo "== part"; $R --plain --skip 7 --length 6 f | cat
echo "== big"; $R --plain --no-squeezing big > big.txt; echo $?
echo "== include"; $R --include f | cat
echo "== none"; $R nothing > /dev/null 2>&1; echo $?
echo "== end"
S
check version "hexyl 0.17.0" "$(part version)"
check "a dump" 2 "$(part plain | grep -c '^|000000[01]0')"
check "its text" 1 "$(part plain | grep -c 'Hello, L|eptOS!_')"
check "colors on a terminal" yes "$(part colors | grep -q $'\e\\[' && echo yes)"
check "from standard input" 1 "$(part stdin | grep -c '48 65 6c 6c 6f')"
check "a part" "4c 65 70 74 4f 53" "$(part part | xargs)"
check "300000 bytes" "0 $(od -An -v -tx1 "$ROOT/tmp/big" | tr -d ' \n' | sha256sum)" "$(part big | xargs) $(tr -d ' \n' < "$ROOT/tmp/big.txt" | sha256sum)"
check "as C" 1 "$(part include | grep -c '0x48, 0x65')"
check "no such file" 1 "$(part none)"
[ $bad = 0 ] || tail -c 3000 "$W/out"
finish
