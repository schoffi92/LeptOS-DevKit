#!/bin/bash
# run_leptos_tests.sh - the pack's ninja with LeptOS's own C library, in the
# simulator on Linux or WSL (../build.sh first). The simulator has no fork()
# and posix_spawn without process groups, so what runs here runs no commands:
# reading build files, the tools, and what is to be done. The rest:
# run_host_tests.sh.
HERE=$(cd "$(dirname "$0")/.." && pwd)
. "$HERE/../simulator.sh"
D=$ROOT/tmp/t; mkdir "$D"
{ echo 'rule cc'; echo '  command = cc -c $in -o $out'; echo '  description = CC $out'
  for i in $(seq 2000); do echo "build o/$i.o: cc $i.c"; echo > "$D/$i.c"; done; } > "$D/build.ninja"
simulate <<'S'
cd /tmp/t
echo "== version"; $R/ninja --version
echo "== dry"; $R/ninja -n | tail -1
echo "== explain"; $R/ninja -n -d explain o/7.o
echo "== targets"; $R/ninja -t targets all | wc -l
echo "== commands"; $R/ninja -t commands o/9.o
echo "== compdb"; $R/ninja -t compdb cc | grep -c '"file"'
echo "== missing"; rm 5.c; $R/ninja -n o/5.o; echo $?
echo "== bad"; echo oops > bad.ninja; $R/ninja -f bad.ninja; echo $?
echo "== end"
S
check version 1.13.2 "$(part version)"
check "2000 steps to do" 1 "$(part dry | grep -c '2000/2000')"
check "why" yes "$(part explain | grep -q "o/7.o doesn't exist" && echo yes)"
check "-t targets" 2000 "$(part targets | xargs)"
check "-t commands" "cc -c 9.c -o o/9.o" "$(part commands)"
check "-t compdb" 2000 "$(part compdb)"
check "a source that is not there" 1 "$(part missing | tail -1)"
check "a build file with an error" 1 "$(part bad | tail -1)"
[ $bad = 0 ] || tail -c 3000 "$W/out"
finish
