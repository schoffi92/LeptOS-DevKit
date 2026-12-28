#!/bin/bash
# run_leptos_tests.sh - fd with LeptOS's own C library, in the simulator on
# Linux or WSL (../build.sh first).
HERE=$(cd "$(dirname "$0")/.." && pwd)
PROGRAM=fd
. "$HERE/../rust/test/simulator.sh"
mkdir -p "$ROOT/tmp/d/sub/deep" "$ROOT/tmp/d/.hidden"
cd "$ROOT/tmp/d" || exit 1
echo a > a.txt; echo bb > sub/B.txt; echo c > sub/deep/ő.txt; : > sub/none; echo x > no.log; echo '*.log' > .ignore
: > .hidden/h.txt; ln -s a.txt link
for i in $(seq 60); do mkdir -p "many/$i/x"; for j in 1 2 3 4 5; do echo $i > "many/$i/x/$j"; done; done
simulate <<'S'
cd /tmp/d
echo "== colors"; $R "^link$"
echo "== version"; $R --version
echo "== ext"; $R -e txt | sort
echo "== hidden"; $R -H h.txt | cat
echo "== ignored"; $R -I -e log | cat
echo "== many"; $R -t f . many -j 8 | wc -l
echo "== one"; $R -t f . many -j 1 | wc -l
echo "== empty"; $R -t e -t f | cat
echo "== link"; $R -t l | cat
echo "== size"; $R -S +2b -S -3b -e txt | cat
echo "== depth"; $R -d 1 -t d | sort
echo "== abs"; $R -a B.txt | cat
echo "== print0"; $R -0 -e txt . sub | wc -c
echo "== none"; $R -q nothinglikeit; echo "status $?"
echo "== regex"; $R '^.\.txt$' | wc -l
echo "== exec"; $R '^a.txt$' -x /bin/lept-fd -a '^{/}$' | cat
echo "== batch"; $R -e txt . sub -X /bin/lept-fd --version
echo "== end"
S
check version "fd 10.5.2" "$(part version)"
check "-e" "a.txt
sub/B.txt
sub/deep/ő.txt" "$(part ext)"
check "colors on a terminal" 1 "$(part colors | grep -c $'\e\\[')"
check "-H" .hidden/h.txt "$(part hidden)"
check "-I" no.log "$(part ignored)"
check "8 threads" 300 "$(part many | xargs)"
check "1 thread" 300 "$(part one | xargs)"
check "empty files" sub/none "$(part empty)"
check "links" link "$(part link)"
check "sizes" "a.txt sub/B.txt sub/deep/ő.txt" "$(part size | sort | xargs)"
check "-d" "many/ sub/" "$(part depth | xargs)"
check "-a" /tmp/d/sub/B.txt "$(part abs)"
check "-0" 26 "$(part print0 | xargs)"
check "nothing found" "status 1" "$(part none)"
check "a regular expression" 3 "$(part regex | xargs)"
check "-x" /tmp/d/a.txt "$(part exec)"
check "-X" "fd 10.5.2" "$(part batch)"
[ $bad = 0 ] || head -c 6000 "$W/out"
finish
