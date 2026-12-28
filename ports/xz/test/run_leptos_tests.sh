#!/bin/bash
# run_leptos_tests.sh - the pack's xz with LeptOS's own C library, in the
# simulator on Linux or WSL (../build.sh first), with XZ Utils' own test files
# and this machine's xz as the partner.
HERE=$(cd "$(dirname "$0")/.." && pwd)
. "$HERE/../simulator.sh"
"$HERE/build.sh" source "$W/src"
D=$ROOT/tmp/t; mkdir -p "$D/files"
cp "$W"/src/tests/files/*.{xz,lzma,lz} "$D/files/"
seq 300000 > "$D/text"
head -c 1500000 /dev/urandom > "$D/random"
: > "$D/empty"
{ head -c 5000000 /dev/zero; echo middle; head -c 3000000 /dev/zero; } > "$D/holes"
for f in text random empty holes; do cp "$D/$f" "$W/$f"; xz -k -c "$D/$f" > "$D/pc-$f.xz"; done
echo mode > "$D/mode"; chmod 640 "$D/mode"
simulate <<'S'
cd /tmp/t
echo "== version"; $R/xz --version
echo "== pack"; for f in text random empty holes; do $R/xz -k $f; echo "$f $?"; done
echo "== options"; $R/xz -7e -k -c text > text9.xz; echo $?; $R/xz --format=lzma -k -c text > text.lzma; echo $?; $R/xz --x86 --lzma2=dict=64KiB --check=sha256 -c text > textx.xz; echo $?; $R/xz -T4 --block-size=200000 -c text > textb.xz; echo $?
echo "== unpack"; mkdir o; for f in text random empty holes; do cp pc-$f.xz o/$f.xz; $R/xz -d o/$f.xz; echo "$f $?"; done
echo "== pipe"; cat pc-text.xz | $R/xz -dc | wc -l
echo "== files"; for f in files/*; do $R/xz -t $f 2> /dev/null; echo "$f $?"; done
echo "== mode"; $R/xz mode; ls -l mode.xz; $R/xz -d mode.xz; ls -l mode
echo "== exists"; $R/xz -k text; echo $?; $R/xz -kf text; echo $?
echo "== list"; $R/xz -l text.xz
echo "== folder"; $R/xz o; echo $?
echo "== end"
S
check version "xz (XZ Utils) 5.8.5
liblzma 5.8.5" "$(part version)"
check "packing" "text 0 random 0 empty 0 holes 0" "$(part pack | xargs)"
for f in text random empty holes; do check "this machine's xz unpacks $f" "$(sha256sum < "$W/$f")" "$(xz -dc "$D/$f.xz" | sha256sum)"; done
check "options" "0 0 0 0" "$(part options | xargs)"
for f in text9.xz text.lzma textx.xz textb.xz; do check "this machine's xz unpacks $f" "$(sha256sum < "$W/text")" "$(xz -dc "$D/$f" | sha256sum)"; done
check "unpacking" "text 0 random 0 empty 0 holes 0" "$(part unpack | xargs)"
for f in text random empty holes; do check "$f as it was (holes and all)" "$(sha256sum < "$W/$f")" "$(sha256sum < "$D/o/$f")"; done
check "in a pipe" 300000 "$(part pipe | xargs)"
check "XZ Utils' good, bad and unsupported files" "$(cd "$D"; for f in files/*; do
    case $f in files/good-*) echo "$f 0" ;; files/unsupported-check.xz) echo "$f 2" ;; *) echo "$f 1" ;; esac; done)" "$(part files)"
check "permissions stay" 2 "$(part mode | grep -c '^-rw-r-----')"
check "a file that is there: kept, or with -f replaced" "1 0" "$(part exists | grep -x '[0-9]' | xargs)"
check "-l" 1 "$(part list | grep -c 'text.xz')"
check "a folder is left alone" 1 "$(part folder | tail -1)"
[ $bad = 0 ] || tail -c 3000 "$W/out"
finish
