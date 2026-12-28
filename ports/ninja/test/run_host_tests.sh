#!/bin/bash
# run_host_tests.sh - Ninja with the port's patch, on Linux or in WSL: builds
# in folders whose files have no times, as on RatFS (notimes.c), and in one
# where they have. Everything is in a new folder of its own, WORK, which stays
# (default: made by mktemp).
HERE=$(cd "$(dirname "$0")/.." && pwd)
W=${WORK:-$(mktemp -d)}
JOBS=${JOBS:-6} CXX=${CXX:-g++}
good=0 bad=0
check() {
    if [ "$2" = "$3" ]; then good=$((good + 1)); echo "PASS $1"
    else bad=$((bad + 1)); echo "FAIL $1"; diff <(echo "$2") <(echo "$3") | head -20; fi
}

"$HERE/build.sh" source "$W/src" || exit 1
cd "$W" || exit 1
gcc -O2 -Wall -shared -fPIC -o notimes.so "$HERE/test/notimes.c" -ldl || exit 1
mkdir o gone
(cd src/src && ls ./*.cc | grep -v 'win32\|test\|bench\|browse\|\.in\.cc\|fuzz') | sed 's|^\./||' \
    | xargs -P "$JOBS" -I{} "$CXX" -O1 -std=c++17 -DUSE_PPOLL=1 -DNINJA_CONTENT_TIMES -iquote src/src -c src/src/{} -o o/{}.o || exit 1
"$CXX" -o ninja o/*.o -lpthread || exit 1

N() { NOTIMES=$W/t LD_PRELOAD=$W/notimes.so "$W/ninja" "$@" 2>&1; }
folder() { mkdir -p "$W/$1"; cd "$W/$1" || exit 1; }
ran() { grep -c '^\[[0-9]*/[0-9]*\]'; }
nothing="ninja: no work to do."

# ---- No times at all: what changed goes by content ----------------------
folder t/deps
cat > build.ninja <<'X'
rule cc
  command = sh ./cc.sh $in $out
  depfile = $out.d
  deps = gcc
rule cat
  command = cat $in > $out
rule gen
  command = sh ./same.sh $out
  restat = 1
build a.o: cc a.c
build b.o: cc b.c
build prog: cat a.o b.o
build made: gen a.c
build last: cat made
X
# A compiler: "#name" in a source takes in that file.
cat > cc.sh <<'X'
h=$(sed -n 's/^#//p' $1)
cat $1 $h > $2
echo "$2: $1 $h" > $2.d
X
# Writes its file only if that is new.
echo '[ -f $1 ] || echo same > $1' > same.sh
echo '#h.h' > a.c; echo b > b.c; echo header > h.h
check "the first build does it all" 5 "$(N | ran)"
check "it goes by content: there is a .ninja_times" yes "$([ -s .ninja_times ] && echo yes)"
check "then nothing" "$nothing" "$(N)"
check "and again nothing" "$nothing" "$(N)"
echo b2 > b.c
check "a changed source: its object and the program" 2 "$(N | ran)"
check "the program has it" b2 "$(tail -1 prog)"
echo header2 > h.h
check "a changed header (from the .d file)" 2 "$(N | ran)"
check "the program has that" 1 "$(grep -c header2 prog)"
check "then nothing" "$nothing" "$(N)"
echo header2 > h.h
check "the same bytes written again: nothing" "$nothing" "$(N)"
echo '//' >> a.c
N > ../out
check "restat: made runs, but it is the same, so last does not" "1 0" "$(grep -c 'same.sh' ../out) $(grep -c 'cat made' ../out)"
check "then nothing" "$nothing" "$(N)"
mv b.o "$W/gone/"
N > /dev/null
check "an object that went away is made again" b2 "$(cat b.o)"
check "then nothing" "$nothing" "$(N)"
echo broken > b.o
N > /dev/null
check "a changed output is made again" b2 "$(cat b.o)"
sed -i 's/^  command = cat .*/  command = cat $in > $out; true/' build.ninja
check "a changed command" 2 "$(N | ran)"
check "then nothing" "$nothing" "$(N)"
mv .ninja_times "$W/gone/"
N > /dev/null
check "without its .ninja_times: after one build, nothing" "$nothing" "$(N)"
echo b3 > b.c
N > /dev/null
check "and changes count" b3 "$(tail -1 prog)"

# ---- A command that fails, and one stopped by Ctrl-C ---------------------
folder t/fail
printf 'rule r\n  command = echo half > $out; cat ok\nbuild x: r in\n' > build.ninja; echo 1 > in
N > /dev/null; check "a failed command" 1 $?
echo fine > ok
check "runs again" 1 "$(N | ran)"
folder t/stop
printf 'rule r\n  command = echo half > $out; sleep $$(cat time); echo whole > $out\nbuild y: r in\n' > build.ninja; echo 1 > in; echo 5 > time
NOTIMES=$W/t LD_PRELOAD=$W/notimes.so timeout -s INT 1 "$W/ninja" > /dev/null 2>&1
echo 0 > time
N > /dev/null; check "Ctrl-C: made whole the next time" whole "$(cat y)"

# ---- A build file that is made by a rule, as CMake's ---------------------
folder t/regen
printf 'rule re\n  command = sh ./gen.sh\n  generator = 1\nbuild build.ninja: re list\nrule t\n  command = cat $in > $out\n' > head
cat > gen.sh <<'X'
echo x >> regenerated
{ cat head; for i in $(cat list); do echo "build $i.out: t $i.in"; done; } > build.ninja
X
echo 1 > 1.in; echo 2 > 2.in; echo 1 > list; sh gen.sh
N > /dev/null; check "a generated build file" 1 "$(cat 1.out)"
echo 1 2 > list; N > /dev/null
check "its list changed: remade, and what is new is built" 2 "$(cat 2.out)"
a=$(wc -l < regenerated); N > /dev/null; N > /dev/null
check "not made again after that" "$a" "$(wc -l < regenerated)"

# ---- Many jobs -----------------------------------------------------------
folder t/many
{ printf 'rule r\n  command = echo $out > $out\n'; for i in $(seq 300); do echo "build o$i: r"; done; } > build.ninja
last=$(ulimit -n 32; N -j 20 | tail -1 | grep -o '300/300')
check "300 jobs, 20 at once (the most on LeptOS), with 32 descriptors" "300/300 300" "$last $(ls o* | wc -l)"

# ---- Where files have times: as upstream ---------------------------------
folder times
printf 'rule r\n  command = cat $in > $out\nbuild o: r i\n' > build.ninja; echo 1 > i
check "with times: builds" 1 "$("$W/ninja" | ran)"
check "with times: nothing more" "$nothing" "$("$W/ninja")"
sleep 0.05; touch i
check "with times: a touched source counts, as upstream" 1 "$("$W/ninja" | ran)"
check "with times: no .ninja_times" no "$([ -e .ninja_times ] && echo yes || echo no)"

echo "$good checks passed, $bad failed (in $W)"; [ $bad = 0 ]
