#!/bin/bash
# run_leptos_tests.sh - the pack's own program, with LeptOS's C library, in
# the simulator on Linux or WSL (ports/vnc/test/leptrun.c). The simulator has
# no fork(), so only what works in one process: sending to an rsync server,
# which is this machine's rsync on 127.0.0.1. First: ../build.sh.
set -u

HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../../.." && pwd)
W=${WORK:-$HOME/.cache/leptos-rsync-sim}
P=${RSYNC_PORT:-22883}
BIN=$HERE/../build/rsync
[ -x "$BIN" ] || { echo "run_leptos_tests.sh: run ../build.sh first" >&2; exit 1; }
rm -rf "$W"
mkdir -p "$W/inc" "$W/mod" "$W/lib"
cd "$W" || exit 1
ln -s "$DK/include/rat" inc/rat
gcc -O2 -w -fno-stack-protector -static-pie -Iinc -o leptrun "$DK/ports/vnc/test/leptrun.c" || exit 1
cp "$BIN" rsync
cp -L "$DK"/lib/libc.so* lib/
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy LEPTOS_SIM_STATE=$W/sim
"$DK/bin/leptos-sim" --fresh -- true > /dev/null 2>&1
cp leptrun sim/root/bin/

S=sim/root/tmp/src
mkdir -p "$S/sub/deep" "$S/empty"
echo hello > "$S/a.txt"
head -c 3000000 /dev/urandom > "$S/sub/big"
for i in $(seq 300); do echo "$i" > "$S/sub/deep/f$i"; done
echo ü > "$S/sub/deep/árvíztűrő"
: > "$S/none"
printf 'port = %s\naddress = 127.0.0.1\nuse chroot = no\npid file = %s/pid\nlog file = %s/log\n[mod]\npath = %s/mod\nread only = no\n' "$P" "$W" "$W" "$W" > conf
rsync --daemon --config=conf
for i in 1 2 3 4 5 6 7 8 9 10; do [ -f pid ] && break; sleep 0.2; done

cat > sim/root/tmp/go.sh <<EOF
R="leptrun $W/lib $W/rsync"
U=rsync://127.0.0.1:$P/mod
\$R --version; echo "version \$?"
\$R -a /tmp/src/ \$U/abs/; echo "absolute \$?"
cd /tmp
\$R -az src \$U/; echo "relative \$?"
echo HELLO > /tmp/src/a.txt
\$R -av --stats src \$U/; echo "again \$?"
\$R -aH --exclude=deep --remove-source-files src/ \$U/moved/; echo "moved \$?"
\$R -a /tmp/nothere \$U/; echo "missing \$?"
\$R --daemon; echo "daemon \$?"
EOF
cp -r "$S" before
timeout 55 "$DK/bin/leptos-sim" -- sh /tmp/go.sh > out 2>&1
kill "$(cat pid)"
fails=0
check() { if [ "$2" = "$3" ]; then echo "PASS $1"; else echo "FAIL $1: got [$2], want [$3]"; fails=$((fails + 1)); fi; }
code() { sed -n "s/^$1 \([0-9]*\)\$/\1/p" out; }
check "--version" "$(code version) $(grep -c 'rsync  version 3.5.2' out) $(grep -c '64-bit inums' out)" "0 1 1"
check "push, an absolute path" "$(code absolute) $(diff -r before mod/abs 2>&1 | head -3)" "0 "
check "push, a relative path, compressed" "$(code relative) $(diff -r before/sub mod/src/sub 2>&1 | head -3)" "0 "
check "a changed file" "$(code again) $(cat mod/src/a.txt) $(sed -n 's/^Number of regular files transferred: //p' out)" "0 HELLO 1"
check "--remove-source-files" "$(code moved) $(ls -A "$S" | tr '\n' ' ')$(cmp mod/moved/sub/big before/sub/big)" "0 empty sub "
check "no such file" "$(code missing)" 23
check "--daemon is refused" "$(code daemon)" 4
[ $fails -eq 0 ] || { grep -vE '^(PASS|mountd|simscreen|inputd|audiod|simsound)' out | head -60; }
exit $fails
