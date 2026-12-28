#!/bin/bash
# run_leptos_tests.sh - ripgrep with LeptOS's own C library, in the simulator
# on Linux or WSL (../build.sh first).
HERE=$(cd "$(dirname "$0")/.." && pwd)
PROGRAM=rg
. "$HERE/../rust/test/simulator.sh"
mkdir -p "$ROOT/tmp/d/sub/deep" "$ROOT/tmp/d/.hidden"
cd "$ROOT/tmp/d" || exit 1
echo "a needle here" > a.txt; echo "Needle" > sub/b.c; echo "needle ű" > sub/deep/ő.txt
echo needle > no.log; echo '*.log' > .ignore; echo needle > .hidden/x
printf 'needle\0' > bin; seq 300000 > long
for i in $(seq 60); do mkdir -p "many/$i/x"; for j in 1 2 3 4 5; do echo needle > "many/$i/x/$j"; done; done
simulate <<'S'
cd /tmp/d
echo "== colors"; $R needle a.txt
echo "== version"; $R --version
echo "== plain"; $R --sort path -n needle a.txt sub | cat
echo "== case"; $R --sort path -il needle -g '!many' | cat
echo "== hidden"; $R --hidden --no-ignore -l needle .hidden no.log --sort path | cat
echo "== many"; $R -c needle many --threads 8 | wc -l
echo "== one"; $R -c needle many --threads 1 | wc -l
echo "== pcre2"; $R -oP '(?<=a )needle' a.txt | cat
echo "== jit"; $R --pcre2-version
echo "== backref"; $R -cP '^(\d)(\d)\2\1$' long
echo "== unicode"; $R -o '\w+$' sub/deep | cat
echo "== replace"; $R needle -r pin a.txt | cat
echo "== json"; $R --json needle a.txt | grep -c '"type":"match"'
echo "== long"; $R -c '7$' long
echo "== stdin"; echo "x needle" | $R needle | cat
echo "== none"; $R nothinglikeit sub; echo "status $?"
echo "== missing"; $R x /tmp/nowhere; echo "status $?"
echo "== output"; $R -l needle . -g '!many' > out; $R -c . out
echo "== types"; $R -tc -il needle | cat
echo "== end"
S
check version "ripgrep 16.0.0" "$(part version | head -1)"
check "folders, line numbers" "a.txt:1:a needle here
sub/deep/ő.txt:1:needle ű" "$(part plain)"
check "colors on a terminal" 1 "$(part colors | grep -c $'\e\\[')"
check "-i, .ignore" "a.txt
sub/b.c
sub/deep/ő.txt" "$(part case)"
check "--hidden --no-ignore" ".hidden/x
no.log" "$(part hidden)"
check "8 threads" 300 "$(part many | xargs)"
check "1 thread" 300 "$(part one | xargs)"
check "-P" needle "$(part pcre2)"
check "-P: machine code" 1 "$(part jit | grep -c 'JIT is available')"
check "-P: back references" 90 "$(part backref)"
check "Unicode" "sub/deep/ő.txt:ű" "$(part unicode)"
check "-r" "a pin here" "$(part replace)"
check "--json" 1 "$(part json | xargs)"
check "a long file" 30000 "$(part long)"
check "standard input" "x needle" "$(part stdin)"
check "no match" "status 1" "$(part none)"
check "no such file" "status 2" "$(part missing | tail -1)"
check "output into the folder" 2 "$(part output)"
check "-t" "sub/b.c" "$(part types)"
[ $bad = 0 ] || head -c 6000 "$W/out"
finish
