#!/bin/bash
# run_host_tests.sh - fd's checks, on Linux or in WSL (../build.sh first). The
# pack's own program runs, on a C library that behaves as LeptOS's
# (ports/rust/test/shim): what LeptOS needs is checked here, and fd's own tests
# run too.
HERE=$(cd "$(dirname "$0")/.." && pwd)
PROGRAM=fd
. "$HERE/../rust/test/program.sh"
fd() { (cd "$D" && $CLEAN SHIM_CPUS="${CPUS:-1}" "$OUT/fd" "$@" 2>&1); }
D=$OUT/d; mkdir "$D"

check "version" "fd 10.5.2" "$(fd --version)"
for i in $(seq 200); do mkdir -p "$D/many/$((i % 40))/a/b"; echo $i > "$D/many/$((i % 40))/a/b/$i.txt"; done
check "-e" 200 "$(fd -e txt | wc -l)"

# 32 descriptors, 63 threads
# (a folder that finds no descriptor left would be missing without a word)
for j in 1 2 200; do
    for k in $(seq 15); do fd -j $j -e txt -x cat; done > "$OUT/x"
    check "-x with -j $j, 15 times" "$(seq 200 | sed 's/^/15 /')" "$(sort -n "$OUT/x" | uniq -c | awk '{print $1, $2}')"
done
for k in $(seq 40); do fd -j 200 -e txt --show-errors | wc -l; done > "$OUT/x"
check "-j 200, 40 times" "40 200" "$(uniq -c "$OUT/x" | xargs)"
# A program starts with 64 arguments and 4096 bytes at most.
check "-X" "$(seq 200)" "$(fd -e txt -X cat | sort -n)"
check "-X: how many at once" "yes" "$(fd -e txt -X sh -c 'echo $#' x | awk '{n += $1; if ($1 > 60) big = 1} END {print n == 200 && NR < 8 && !big ? "yes" : "no: " NR " times, " n}')"
long=$(printf 'n%.0s' $(seq 100)); mkdir "$D/long"; for i in $(seq 90); do : > "$D/long/$long$i.x"; done
check "-X with long names" 90 "$(fd -e x -X sh -c 'for f; do echo; done' x | wc -l)"
check "-x: a command that is not there" "[fd error]: Command not found: \"no-such\"" "$(fd '^7.txt$' -x no-such)"

# LeptOS's ls knows no --color.
printf '#!/bin/sh\necho "ls $*"\n' > "$OUT/bin/ls"; chmod +x "$OUT/bin/ls"
check "-l" "ls -l -h -d many/7/a/b/7.txt" "$(cd "$D"; $CLEAN PATH="$OUT/bin" "$OUT/fd" -l --color always '^7.txt$' 2>&1 | sed 's, \./, ,')"
rm "$OUT/bin/ls"

u=$(id -un) g=$(id -gn)
check "--owner" 1 "$(fd --owner "$u:$g" '^7.txt$' | wc -l)"
check "--owner, not" 0 "$(fd --owner "!$u" '^7.txt$' | wc -l)"
check "--owner, nobody we know" 1 "$(fd --owner no-such-user . | grep -c "is not a recognized user")"
check "--owner, a group" 1 "$(fd --owner ":no-such-group" . | grep -c "is not a recognized group")"
chmod +x "$D/many/7/a/b/7.txt"
check "-t x" "many/7/a/b/7.txt" "$(fd -t x)"
check "host name in links" 1 "$(fd --hyperlink=always '^7.txt$' | grep -c "file://$(hostname)/")"

# RatFS keeps no times: they read as 0.
touch -d @0 "$D/many/7/a/b/7.txt"
check "--changed-within, a file without time" 0 "$(fd --changed-within 10weeks '^7.txt$' | wc -l)"
check "--changed-before, a file without time" 1 "$(fd --changed-before 10weeks '^7.txt$' | wc -l)"

mkdir -p "$D/loop/in"; ln -s .. "$D/loop/in/up"
check "-L stops at a loop" 1 "$(fd -L . loop | grep -c 'loop/in/$')"
check "a reader that leaves" 1 "$(fd . | head -1 | wc -l)"

# Ctrl-C while the output is coloured: ends as if it had not been caught.
mkfifo "$OUT/pipe"
(cd "$D" && exec $CLEAN LS_COLORS='di=01;34' SHIM_CPUS=1 "$OUT/fd" --color always -j 1 . / > "$OUT/pipe" 2>/dev/null) &
pid=$!
exec 7< "$OUT/pipe"; head -c 1000 <&7 > /dev/null
kill -INT $pid; sleep 0.3; kill -INT $pid 2>/dev/null; cat <&7 > /dev/null
wait $pid; check "Ctrl-C" 130 $?
exec 7<&-

upstream CARGO_BIN_EXE_fd "--no-default-features"
finish
