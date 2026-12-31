#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# run_native_tests.sh - the engine and the pedals on this system, Linux or
# FreeBSD, with the compiler's checkers for memory and for threads. After
# ../build.sh. With the devkit's folder in DK, for its <audio.h>, the window's
# player as well.
HERE=$(cd "$(dirname "$0")/.." && pwd)
cd "$HERE" || exit 1
SYSTEM=$(sh tools/system.sh) || exit 1
NATIVE=build/$SYSTEM
CC=${CC:-cc}
W=$(mktemp -d)
trap 'rm -rf "${W:?}"' EXIT
good=0 bad=0
check() {       # check WHAT WANT GOT
    if [ "$2" = "$3" ]; then good=$((good + 1)); echo "PASS $1"
    else bad=$((bad + 1)); echo "FAIL $1"; echo "  wanted: $2"; echo "  got:    $3"; fi
}
# Addresses that are not random: the checkers of older compilers (GCC 9) crash
# with as much of that as newer Linux has.
FIXED=
if [ "$(uname -s)" = Linux ] && setarch -R true 2> /dev/null; then FIXED="setarch -R"; fi
JOBS=
job() { "$@" & JOBS="$JOBS $!"; }
done_all() { for j in $JOBS; do wait "$j" || exit 1; done; JOBS=; }
last() { tail -n 1 "$W/$1.out"; }
threads() { [ "$KINDS" != address ]; }
warnings() { cat "$@" | grep -ac WARNING; }

WARN="-std=gnu11 -Wall -Wextra -Wno-misleading-indentation -Iinclude -Isrc -g -O1"
MEMORY="$CC $WARN -fsanitize=address,undefined"
BOARD="src/board.c src/links.c src/shelf.c src/effect.c src/cell.c src/wire.c src/pack.c src/json.c src/guard.c src/wav.c src/record.c"
AUDIO=
if [ -n "$DK" ]; then AUDIO=1; mkdir "$W/h"; cp "$DK/include/audio.h" "$DK/include/lsound.h" "$W/h/"; ln -s "$DK/include/rat" "$W/h/rat"; fi
job $MEMORY -o "$W/looper" test/test_looper.c pedals/looper/looper.c src/wav.c -lm
job $MEMORY -o "$W/pedals" test/test_pedals.c src/guard.c -lm -ldl
job $MEMORY -o "$W/protect" test/test_protect.c src/protect.c -lm
job $MEMORY -o "$W/effects" test/test_effects.c -lm -ldl
job $MEMORY -o "$W/fxrun" tools/fxrun.c src/guard.c src/wav.c src/record.c -lm -ldl
[ -z "$AUDIO" ] || job $MEMORY -I"$W/h" -o "$W/out" test/test_out.c src/out.c src/protect.c src/guard.c src/record.c src/wav.c -lm
# The thread checker, if it can run a program that does nothing here.
KINDS="address thread"
echo 'int main(void) { return 0; }' > "$W/nothing.c"
if ! $CC -fsanitize=thread -o "$W/nothing" "$W/nothing.c" 2> /dev/null || ! $FIXED timeout 20 "$W/nothing"; then KINDS=address; fi
for k in $KINDS; do
    if [ $k = address ]; then T=$MEMORY; else T="$CC $WARN -fsanitize=thread"; fi
    for d in so packs bad badso 1 2 3 4 5 6 7 8 1.tmp 2.tmp 3.tmp 4.tmp; do mkdir -p "$W/$k/$d"; done
    job $T -o "$W/$k/sacl-cell" tools/cell.c src/effect.c src/wire.c -ldl -lpthread -lm
    job $T -fPIC -shared -o "$W/$k/badso/boost.so" test/bad_effect.c
    job $T -o "$W/$k/board" test/test_board.c $BOARD -lm -ldl -lz -lpthread
    job $T -Iapp -o "$W/$k/midi" test/test_midi.c app/midi_in.c src/midi.c $BOARD -lm -ldl -lz -lpthread
    [ -z "$AUDIO" ] || job $T -I"$W/h" -Iapp -o "$W/$k/player" test/test_player.c test/no_lsound.c app/player.c app/card.c app/output.c src/out.c src/protect.c $BOARD -lm -ldl -lz -lpthread
    [ -z "$AUDIO" ] || job $T -I"$W/h" -Iapp -o "$W/$k/card" test/test_card.c app/player.c app/card.c src/out.c src/protect.c $BOARD -lm -ldl -lz -lpthread
    for e in "$NATIVE"/*.so; do
        id=$(basename "$e" .so)
        job $T -fPIC -shared -o "$W/$k/so/$id.so" pedals/*/"$id.c" -lm
    done
done
done_all
for k in $KINDS; do
    python3 -I test/host_packs.py "$SYSTEM" "$W/$k/so" "$W/$k/packs" pedals/*/*.saclpedal
    python3 -I test/host_packs.py "$SYSTEM" "$W/$k/badso" "$W/$k/bad" pedals/boost/*.saclpedal
done

# The boards (and the player) twice: together, and with every effect in a
# process of its own. (To print where a crash was takes the checker longer than
# the engine waits for a pedal.)
for k in $KINDS; do
    P=$W/$k; T=; [ $k = address ] || T=thread
    $FIXED "$P/board" "$P/packs" "$P/1" boards "$P/1.tmp" $T > "$W/board-$k.out" 2>&1 &
    ASAN_OPTIONS=symbolize=0 SACL_CELL=$P/sacl-cell $FIXED "$P/board" "$P/packs" "$P/2" boards "$P/2.tmp" $T > "$W/cells-$k.out" 2>&1 &
    $FIXED "$P/midi" "$P/packs" "$P/7" > "$W/midi-$k.out" 2>&1 &
    ASAN_OPTIONS=symbolize=0 SACL_CELL=$P/sacl-cell $FIXED "$P/midi" "$P/packs" "$P/8" > "$W/midi-cells-$k.out" 2>&1 &
    [ -n "$AUDIO" ] || continue
    $FIXED "$P/player" "$P/packs" "$P/3" "$P/3.tmp" > "$W/player-$k.out" 2>&1 &
    ASAN_OPTIONS=symbolize=0 SACL_CELL=$P/sacl-cell $FIXED "$P/player" "$P/packs" "$P/4" "$P/4.tmp" > "$W/player-cells-$k.out" 2>&1 &
    $FIXED "$P/card" "$P/packs" "$P/5" > "$W/card-$k.out" 2>&1 &
    ASAN_OPTIONS=symbolize=0 SACL_CELL=$P/sacl-cell $FIXED "$P/card" "$P/packs" "$P/6" > "$W/card-cells-$k.out" 2>&1 &
done
$FIXED "$W/protect" > "$W/protect.out" 2>&1 &
$FIXED "$W/looper" > "$W/looper.out" 2>&1 &
$FIXED "$W/pedals" "$NATIVE" > "$W/pedals.out" 2>&1 &
$FIXED "$W/effects" "$W/address/so" > "$W/effects.out" 2>&1 &
wait
check "the looper" "0 failed" "$(last looper)"
check "the other pedals and the guard" "0 failed" "$(last pedals)"
check "gate, compressor, delay and limiter" "0 failed" "$(last effects)"
check "the volume and the speakers' protection" "0 failed" "$(last protect)"
check "boards" "0 failed" "$(last board-address)"
threads && check "boards, with the thread checker" "0 failed 0" "$(last board-thread) $(warnings "$W/board-thread.out")"
check "effects in processes of their own, a crash, a stuck one" "0 failed" "$(last cells-address)"
threads && check "and changes, with the thread checker" "0 failed 0" "$(last cells-thread) $(warnings "$W/cells-thread.out")"
check "MIDI" "0 failed" "$(last midi-address)"
threads && check "MIDI, with the thread checker" "0 failed 0" "$(last midi-thread) $(warnings "$W/midi-thread.out")"
check "MIDI, with effects in processes of their own" "0 failed" "$(last midi-cells-address)"
threads && check "and both" "0 failed 0" "$(last midi-cells-thread) $(warnings "$W/midi-cells-thread.out")"
if [ -n "$AUDIO" ]; then
    $FIXED "$W/out" > "$W/out.out" 2>&1
    check "a channel of audiod's" "0 failed" "$(last out)"
    check "SACL as a sound card" "0 failed" "$(last card-address)"
    threads && check "and with the thread checker" "0 failed 0" "$(last card-thread) $(warnings "$W/card-thread.out")"
    check "and with effects in processes of their own" "0 failed" "$(last card-cells-address)"
    threads && check "and both" "0 failed 0" "$(last card-cells-thread) $(warnings "$W/card-cells-thread.out")"
    check "the window's player" "0 failed" "$(last player-address)"
    threads && check "the window's player, with the thread checker" "0 failed 0" "$(last player-thread) $(warnings "$W/player-thread.out")"
    check "the player, with effects in processes of their own" "0 failed" "$(last player-cells-address)"
    threads && check "and that with the thread checker" "0 failed 0" "$(last player-cells-thread) $(warnings "$W/player-cells-thread.out")"
fi
grep -a "FAIL\|ERROR\|WARNING" "$W"/*.out | grep -av "cells-address.*ERROR: AddressSanitizer: SEGV"

# The tools as they are built, with the packs as they are packed.
python3 -I - "$W" <<'P'
import math, struct, sys, wave
w = wave.open(sys.argv[1] + "/in.wav", "wb")
w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
w.writeframes(b"".join(struct.pack("<hh", *[int(8000 * math.sin(i * math.tau * 220 / 48000)) if i < 48000 else 0] * 2)
                       for i in range(48000 * 4)))
P
mkdir "$W/all" "$W/cache"; cp pedals/*/*.saclpedal "$W/all/"
run() { "$NATIVE/bin/boardrun" --cache "$W/cache" "$@" > "$W/o" 2>&1; }
run "$W/all" boards/two-ways.saclboard "$W/in.wav" "$W/a.wav"; check "boardrun: the pedals as packed" 0 $?
run --cells "$NATIVE/bin/sacl-cell" "$W/all" boards/two-ways.saclboard "$W/in.wav" "$W/b.wav"; check "boardrun: and in processes" 0 $?
cmp "$W/a.wav" "$W/b.wav"; check "with the same sound" 0 $?
mkdir "$W/other"; python3 -I test/host_packs.py plan9-x86_64 "$NATIVE" "$W/other" pedals/*/*.saclpedal
echo '{"format": 1, "kind": "board", "name": "x", "pedals": [{"id": "b", "pedal": "cleanboost", "version": "1.0", "on": true}]}' > "$W/b.saclboard"
run "$W/other" "$W/b.saclboard" "$W/in.wav" "$W/c.wav"
check "a pedal for another system says so" 1 "$(grep -c "no build for $SYSTEM" "$W/o")"
"$NATIVE/bin/cellbench" "$W/all" "$W/cache" "$NATIVE/bin/sacl-cell" cleanboost 0.1 > "$W/o" 2>&1; check "cellbench runs" "0 31" "$? $(grep -c . "$W/o")"

# Times.
$FIXED "$W/fxrun" "$NATIVE/trouble.so" "$W/in.wav" "$W/o.wav" 3:slow=1 > "$W/o" 2>&1; check "too slow is noticed" 3 $?; cat "$W/o"
$FIXED "$W/fxrun" "$NATIVE/bench.so" "$W/in.wav" "$W/o.wav" > "$W/o" 2>&1; check "and others are not called slow" 0 $?

# What pack_pedal.py must take and refuse: pedal.json changed by one line.
try() {     # try NAME WANT PYTHON: p is the pedal
    rm -rf "$W/p"; cp -r pedals/boost "$W/p"
    python3 -c "import json; f='$W/p/pedal.json'; p=json.load(open(f)); c=p['controls']; $3; json.dump(p,open(f,'w'))"
    python3 tools/pack_pedal.py "$W/p" LICENSE "$SYSTEM=$NATIVE/boost.so" > "$W/o" 2>&1
    check "packing: $1" "$2" "$?"
}
KNOB="c[0]['sets']=[{'set':'boost.gain','from':20,'to':-6},{'set':'boost.bypass','from':0,'to':0}]"
try "a knob for several settings" 0 "$KNOB; c[0]['start']=0.5"
try "but it needs a start" 1 "$KNOB"
try "and ranges that exist" 1 "$KNOB; c[0]['start']=0.5; c[0]['sets'][0]['to']=99"
try "an unknown parameter" 1 "c[0]['sets']='boost.volume'"
try "a knob as a button" 1 "c[0]['type']='button'"
try "a wrong choice" 1 "c[1]['choices'][1]='Off'"

# Boards: the example, then with one thing changed.
python3 tools/check_board.py boards/*.saclboard > "$W/o"; check "the example boards" 0 $?
board() {   # board NAME WANT PYTHON: p is its pedals
    python3 -c "import json; b=json.load(open('boards/guitar.saclboard')); p=b['pedals']; $3; json.dump(b,open('$W/b.saclboard','w'))"
    check "board: $1" "$2" "$(python3 tools/check_board.py "$W/b.saclboard" | sed 's/^[^ ]*: //')"
}
board "in another order" good "p.reverse()"
board "one pedal twice" good "p.append(dict(p[3], id='eq2'))"
board "but not under one name" "two pedals are called eq" "p.append(p[3])"
board "a pedal nobody has" "no such pedal: fuzz" "p[0]['pedal']='fuzz'"
board "a setting out of range" "eq: eq.hz125 is a number from -15 to 15" "p[3]['settings']['eq.hz125']=20"
board "a wrong choice" "octave: octave.octave is one of: 2 down, 1 down, Same, 1 up, 2 up" "p[2]['settings']['octave.octave']='3 up'"
board "it does not start a recording" "looper: looper.slot1 is not kept: a board never starts it by itself" "p[4]['settings']['looper.slot1']='Recording'"
two() {   # two NAME WANT PYTHON: the same for the board with two ways
    python3 -c "import json; b=json.load(open('boards/two-ways.saclboard')); p=b['pedals']; $3; json.dump(b,open('$W/b.saclboard','w'))"
    check "board: $1" "$2" "$(python3 tools/check_board.py "$W/b.saclboard" | sed 's/^[^ ]*: //')"
}
two "the mixer with the clean input" good "p[3]['in']=['input','eq']"
two "an input with nothing on it" good "p[3]['in']=[None,'eq']"
two "no such output" "octave: split has no output 3" "p[1]['in']=['split:3']"
two "no cable back: that would howl" "octave: nothing before it is called mix" "p[1]['in']=['mix']"
two "nor to itself" "eq: nothing before it is called eq" "p[2]['in']=['eq']"
two "too many inputs" "eq: it has 1 input" "p[2]['in']=['split:1','split:2']"
links() {   # links NAME WANT LINK
    board "$1" "$2" "b['midi']=[$3]"
}
links "a MIDI link" good "{'control': 74, 'channel': 2, 'pedal': 'eq', 'set': 'eq.hz125', 'from': -6, 'to': 6}, {'note': 36, 'pedal': 'looper', 'set': 'looper.slot1', 'step': -1}, {'bend': True, 'pedal': 'eq', 'set': 'eq.hz125'}, {'program': 3, 'pedal': 'tuner'}"
links "with no kind, or two" "midi: a link has one of control, note, program and bend" "{'control': 1, 'note': 2, 'pedal': 'eq'}"
links "for a pedal that is not there" "midi: no pedal is called fuzz" "{'control': 1, 'pedal': 'fuzz'}"
links "for no setting" "midi: no such setting: eq.x" "{'control': 1, 'pedal': 'eq', 'set': 'eq.x'}"
links "past the range" "midi: from and to are both there, and in eq.hz125's range" "{'control': 1, 'pedal': 'eq', 'set': 'eq.hz125', 'from': -99, 'to': 0}"
board "nor forwarding" "forward: forward.forward is not kept: a board never starts it by itself" "p[5]['settings']['forward.forward']='On'"

threads || echo "SKIPPED: the thread checker, which does not run here even with an empty program"
echo "$good checks passed, $bad failed"
[ $bad = 0 ]
