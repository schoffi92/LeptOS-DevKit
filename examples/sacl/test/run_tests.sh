#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# run_tests.sh - ../build.sh test runs it: the effects on this machine with
# the address checker, then LeptOS's own fxrun with the effects out of the
# packed pedals, in the simulator.
HERE=$(cd "$(dirname "$0")/.." && pwd)
SIM_DK=$(cd "$HERE/../.." && pwd)
. "$SIM_DK/ports/simulator.sh"
cd "$HERE"
CC="gcc -std=gnu11 -Wall -Wextra -Wno-misleading-indentation -Iinclude -Isrc -g -O1 -fsanitize=address,undefined"
mkdir "$W/h"; cp "$DK/include/audio.h" "$W/h/"; ln -s "$DK/include/rat" "$W/h/rat"
JOBS=
job() { "$@" & JOBS="$JOBS $!"; }
done_all() { for j in $JOBS; do wait "$j" || exit 1; done; JOBS=; }
job $CC -o "$W/t1" test/test_looper.c pedals/looper/looper.c src/wav.c -lm
job $CC -o "$W/t2" test/test_pedals.c src/guard.c -lm -ldl
job $CC -I"$W/h" -o "$W/t3" test/test_out.c src/out.c src/guard.c src/record.c src/wav.c -lm
job $CC -o "$W/fxrun" tools/fxrun.c src/guard.c src/wav.c src/record.c -lm -ldl
BOARD="src/board.c src/shelf.c src/effect.c src/cell.c src/wire.c src/pack.c src/json.c src/guard.c src/wav.c src/record.c"
for s in address,undefined thread; do
    k=${s%,*}; T="gcc -std=gnu11 -Wall -Wextra -Wno-misleading-indentation -Iinclude -Isrc -g -O1 -fsanitize=$s"
    mkdir -p "$W/$k/so" "$W/$k/packs" "$W/$k/cache" "$W/$k/tmp"
    job $T -I"$W/h" -Iapp -o "$W/$k/player" test/test_player.c app/player.c src/out.c $BOARD -lm -ldl -lz -lpthread
    mkdir -p "$W/$k/cache2" "$W/$k/tmp2"
    job $T -o "$W/$k/sacl-cell" tools/cell.c src/effect.c src/wire.c -ldl -lpthread
    mkdir -p "$W/$k/cache3" "$W/$k/tmp3" "$W/$k/cache4" "$W/$k/tmp4" "$W/$k/bad" "$W/$k/badso"
    job $T -fPIC -shared -o "$W/$k/badso/boost.so" test/bad_effect.c
    job $T -o "$W/$k/board" test/test_board.c $BOARD -lm -ldl -lz -lpthread
    for e in pedals/*/effect.json; do
        id=$(python3 -c 'import json, sys; print(json.load(open(sys.argv[1]))["id"])' "$e")
        job $T -fPIC -shared -o "$W/$k/so/$id.so" "$(dirname "$e")/$id.c" -lm
    done
done
job $CC -o "$W/t4" test/test_effects.c -lm -ldl
done_all
for k in address thread; do python3 -I test/host_packs.py "$W/$k/so" "$W/$k/packs" pedals/*/*.saclpedal; python3 -I test/host_packs.py "$W/$k/badso" "$W/$k/bad" pedals/boost/*.saclpedal; done
# Again, with every effect in a process of its own.
for k in address thread; do
    SACL_CELL="$W/$k/sacl-cell" "$W/$k/player" "$W/$k/packs" "$W/$k/cache3" "$W/$k/tmp3" > "$W/$k-cells.out" 2>&1 &
    SACL_CELL="$W/$k/sacl-cell" "$W/$k/board" "$W/$k/packs" "$W/$k/cache4" boards "$W/$k/tmp4" $([ $k = address ] || echo thread) > "$W/$k-cells2.out" 2>&1 &
done
"$W/t4" "$W/address/so" > "$W/t4.out" 2>&1 &
"$W/address/board" "$W/address/packs" "$W/address/cache" boards "$W/address/tmp" > "$W/t5.out" 2>&1 &
"$W/thread/board" "$W/thread/packs" "$W/thread/cache" boards "$W/thread/tmp" thread > "$W/t6.out" 2>&1 &
for k in address thread; do "$W/$k/player" "$W/$k/packs" "$W/$k/cache2" "$W/$k/tmp2" > "$W/$k.out" 2>&1 & done
"$W/t1" > "$W/t1.out" 2>&1 & "$W/t2" build/host > "$W/t2.out" 2>&1 & wait
check "a channel of audiod's, on this machine" "0 failed" "$("$W/t3" | tee "$W/t3.out" | tail -n 1)"
check "the looper, on this machine" "0 failed" "$(tail -n 1 "$W/t1.out")"
check "the other pedals and the guard, on this machine" "0 failed" "$(tail -n 1 "$W/t2.out")"
check "gate, compressor, delay and limiter, on this machine" "0 failed" "$(tail -n 1 "$W/t4.out")"
check "boards, on this machine" "0 failed" "$(tail -n 1 "$W/t5.out")"
check "boards, with the thread checker" "0 failed 0" "$(tail -n 1 "$W/t6.out") $(grep -c "WARNING" "$W/t6.out")"
check "the window's player" "0 failed" "$(tail -n 1 "$W/address.out")"
check "the window's player, with the thread checker" "0 failed 0" "$(tail -n 1 "$W/thread.out") $(grep -c "WARNING" "$W/thread.out")"
check "effects in processes of their own: the player" "0 failed 0 failed" "$(tail -qn 1 "$W"/{address,thread}-cells.out | tr '\n' ' ' | sed 's/ $//')"
check "and boards, a crash, a stuck one" "0 failed" "$(tail -n 1 "$W/address-cells2.out")"
check "and changes, with the thread checker" "0 failed 0" "$(tail -n 1 "$W/thread-cells2.out") $(cat "$W"/thread-cells*.out | grep -c WARNING)"
grep -ah "FAIL\|ERROR\|WARNING" "$W"/*-cells*.out
grep -h "FAIL\|ERROR\|WARNING" "$W"/t?.out "$W/address.out" "$W/thread.out"

# What pack_pedal.py must take and refuse: pedal.json changed by one line.
try() {     # try NAME WANT PYTHON: p is the pedal
    rm -rf "$W/p"; cp -r pedals/boost "$W/p"
    python3 -c "import json; f='$W/p/pedal.json'; p=json.load(open(f)); c=p['controls']; $3; json.dump(p,open(f,'w'))"
    HOST_SO=build/host/boost.so python3 tools/pack_pedal.py "$W/p" build/leptos/boost.so LICENSE > "$W/o" 2>&1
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
board "nor forwarding" "forward: forward.forward is not kept: a board never starts it by itself" "p[5]['settings']['forward.forward']='On'"

cp -L "$DK"/lib/*.so "$W/lib/"        # libgfx and what it needs, by their full names
for f in "$W"/lib/*.so; do
    n=$(readelf -d "$f" | sed -n 's/.*soname: \[\(.*\)\]/\1/p')
    [ -z "$n" ] || [ -e "$W/lib/$n" ] || cp "$f" "$W/lib/$n"
done
# The simulator opens only libraries the program was linked with: so each
# effect gets its fxrun, and is found under its name.
python3 -I - "$HERE/pedals" "$W/lib" "$ROOT/tmp" <<'P'
import glob, io, math, os, struct, sys, wave, zipfile
for name in glob.glob(sys.argv[1] + "/*/*.saclpedal"):
    pedal = zipfile.ZipFile(name)
    for part in pedal.namelist():
        if part.endswith(".saclfx"):
            fx = zipfile.ZipFile(io.BytesIO(pedal.read(part)))
            open("%s/%s.so" % (sys.argv[2], os.path.basename(part)[:-7]), "wb").write(fx.read("effect.so"))
# One second of a 220 Hz tone, then silence.
w = wave.open(sys.argv[3] + "/in.wav", "wb")
w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
w.writeframes(b"".join(struct.pack("<hh", *[int(8000 * math.sin(i * math.tau * 220 / 48000)) if i < 48000 else 0] * 2)
                       for i in range(48000 * 4)))
w = wave.open(sys.argv[3] + "/a.wav", "wb")
w.setnchannels(1); w.setsampwidth(2); w.setframerate(48000)
w.writeframes(b"".join(struct.pack("<h", int(8000 * math.sin(i * math.tau * 110 / 48000))) for i in range(48000)))
# Half a second at 44.1 kHz, mono: 4000 all along.
w = wave.open(sys.argv[3] + "/beat.wav", "wb")
w.setnchannels(1); w.setsampwidth(2); w.setframerate(44100)
w.writeframes(struct.pack("<h", 4000) * 22050)
P
for id in looper boost bench trouble tuner forward eq octave split mix; do
    job "$DK/bin/leptos-cc" -std=gnu11 -O2 -Iinclude -Isrc -o "$W/bin/fx-$id" tools/fxrun.c src/guard.c src/wav.c src/record.c src/out.c \
        -Wl,--no-as-needed "build/leptos/$id.so" -lgfx -lm
done
job "$DK/bin/leptos-cc" -std=gnu11 -O2 -Iinclude -Isrc -o "$W/bin/sacl-cell" tools/cell.c src/effect.c src/wire.c -Wl,--no-as-needed build/leptos/*.so -lm
job "$DK/bin/leptos-cc" -std=gnu11 -O2 -Iinclude -Isrc -o "$W/bin/boards" tools/boardrun.c $BOARD src/out.c \
    -Wl,--no-as-needed build/leptos/*.so -lgfx -lz -lm
done_all
cp boards/*.saclboard pedals/*/*.saclpedal "$ROOT/tmp/"; cp "$W/bin/sacl-cell" "$ROOT/bin/"
simulate <<'L'
echo "== list"; $R/fx-looper looper.so | head -3
echo "== run"; $R/fx-looper looper.so /tmp/in.wav /tmp/out.wav 0:slot1=Recording 1:slot1=Active 3:slot1=Inactive; echo "exit $?"
echo "== wrong"; $R/fx-looper looper.so /tmp/in.wav /tmp/no.wav 0:slot9=1; echo "exit $?"
echo "== file"; $R/fx-looper looper.so /tmp/in.wav /tmp/file.wav 0:dry=0 0:file2=/tmp/beat.wav 0:slot2=Active 2:save2=/tmp/saved.wav | grep length; echo "exit $?"
echo "== tuner"; $R/fx-tuner tuner.so /tmp/a.wav /tmp/x.wav | grep -v cents; echo "exit $?"
echo "== octave"; $R/fx-octave octave.so /tmp/a.wav /tmp/up.wav "0:octave=1 up"; echo "exit $?"; $R/fx-tuner tuner.so /tmp/up.wav /tmp/x.wav | grep "note\|octave"
echo "== eq"; $R/fx-eq eq.so /tmp/in.wav /tmp/flat.wav; echo "exit $?"
echo "== forward"; $R/fx-forward --send /tmp/sent.wav forward.so /tmp/in.wav /tmp/quiet.wav 0:name=Guitar 1:forward=On; echo "exit $?"
echo "== rec"; for i in 1 2; do $R/fx-forward forward.so /tmp/in.wav /tmp/x.wav 0:file=/tmp/take 0:to=Both 0.5:forward=On 1:forward=Off 2:forward=On; done; $R/fx-forward forward.so /tmp/in.wav /tmp/x.wav 0:file=/tmp/none.wav 0:forward=On; echo "exit $?"
echo "== ports"; $R/fx-split --out2 /tmp/b.wav split.so /tmp/in.wav /tmp/a1.wav "2:to=Only A"; echo "exit $?"
$R/fx-mix --in2 /tmp/b.wav mix.so /tmp/a1.wav /tmp/mixed.wav 0:volume1=0.5 0:volume2=0.25; echo "exit $?"
echo "== live"; $R/fx-forward --live forward.so /tmp/in.wav /tmp/quiet.wav 0:name=Guitar 0:forward=On; echo "exit $?"
echo "== boost"; $R/fx-boost boost.so /tmp/in.wav /tmp/same.wav; echo "exit $?"
echo "== tone"; $R/fx-bench bench.so /tmp/in.wav /tmp/tone.wav 0:source=Tone 0:level=0; $R/fx-bench bench.so /tmp/tone.wav /tmp/x.wav | grep left; echo "exit $?"
echo "== loud"; $R/fx-trouble trouble.so /tmp/in.wav /tmp/loud.wav 0.5:loud=1; echo "exit $?"
echo "== invalid"; $R/fx-trouble trouble.so /tmp/in.wav /tmp/invalid.wav 0.5:invalid=1; echo "exit $?"
echo "== board"; $R/boards --linked --show --save /tmp/saved.saclboard /tmp /tmp/two-ways.saclboard /tmp/in.wav /tmp/ways.wav 0.5:eq=off "0.7:+limiter" "0.8:mix.mix.volume1=0.9"; echo "exit $?"
$R/boards --linked /tmp /tmp/saved.saclboard /tmp/in.wav /tmp/ways2.wav; echo "exit $?"
echo "== cells"; $R/boards --linked --cells /bin/sacl-cell /tmp /tmp/two-ways.saclboard /tmp/in.wav /tmp/cells.wav; echo "exit $?"
$R/boards --linked /tmp /tmp/two-ways.saclboard /tmp/in.wav /tmp/whole.wav; echo "exit $?"
echo "== crash"; $R/boards --linked --cells /bin/sacl-cell /tmp /tmp/two-ways.saclboard /tmp/in.wav /tmp/crash.wav 0.2:+trouble 0.5:trouble.trouble.crash=1; echo "exit $?"
echo "== voice"; $R/boards --linked /tmp /tmp/voice.saclboard /tmp/in.wav /tmp/voice.wav; echo "exit $?"
echo "== guitar"; $R/boards --linked --live /tmp /tmp/guitar.saclboard /tmp/in.wav /tmp/guitar.wav 0.1:nobody=on; echo "exit $?"
echo "== end"
L
part board
check "on LeptOS: a board runs, and is changed meanwhile" "exit 0 exit 0" "$(part board | grep exit | tr '\n' ' ' | sed 's/ $//')"
check "on LeptOS: and is saved" "split octave eq mix limiter 0.9 false" "$(python3 -I - "$ROOT/tmp/saved.saclboard" <<'P'
import json, sys
b = json.load(open(sys.argv[1]))["pedals"]
print(*[p["id"] for p in b], b[3]["settings"]["mix.volume1"], str(b[2]["on"]).lower())
P
)"
python3 tools/check_board.py "$ROOT/tmp/saved.saclboard" > "$W/o"; check "on LeptOS: and is a good one" 0 $?
check "on LeptOS: effects in processes of their own, the same sound" "exit 0 exit 0 same" "$(part cells | grep exit | tr '\n' ' ')$(cmp "$ROOT/tmp/cells.wav" "$ROOT/tmp/whole.wav" && echo same)"
check "on LeptOS: one crashes, the board goes on" "exit 3" "$(part crash | tail -n 1)"
check "on LeptOS: a voice" "exit 0" "$(part voice | tail -n 1)"
check "on LeptOS: a change that cannot be" "boardrun: nobody: no such pedal on the board exit 1" "$(part guitar | tr '\n' ' ' | sed 's/ $//')"
check "on LeptOS: it loads" "Looper (looper)" "$(part list | head -n 1)"
check "on LeptOS: it runs" "exit 0" "$(part run | tail -n 1)"
check "on LeptOS: a wrong name is refused" "exit 1" "$(part wrong | tail -n 1)"
check "on LeptOS: the loop is there" "tone tone tone silence" "$(python3 -I - "$ROOT/tmp/out.wav" <<'P'
import struct, sys, wave
w = wave.open(sys.argv[1]); d = struct.unpack("<%dh" % (w.getnframes() * 2), w.readframes(w.getnframes()))
print(*["tone" if 7900 <= max(d[s * 96000 + 9600:s * 96000 + 86400]) <= 8100 else
        "silence" if not any(d[s * 96000 + 9600:s * 96000 + 86400]) else "wrong" for s in range(4)])
P
)"
check "on LeptOS: a WAV file goes into a slot" "length=0.5 exit 0" "$(part file | tr '\n' ' ' | sed 's/ $//')"
check "on LeptOS: and plays, over and over" "4000 4000 4000 4000" "$(python3 -I - "$ROOT/tmp/file.wav" <<'P'
import struct, sys, wave
w = wave.open(sys.argv[1]); d = struct.unpack("<%dh" % (w.getnframes() * 2), w.readframes(w.getnframes()))
print(*[d[s * 96000 + 12000] for s in range(4)])    # not at the edges, where filters ring
P
)"
check "on LeptOS: the tuner hears an A" "note=A octave=2 intune=Yes" "$(part tuner | grep "note\|octave\|intune" | tr '\n' ' ' | sed 's/ $//')"
cmp -s "$ROOT/tmp/in.wav" "$ROOT/tmp/flat.wav"; check "on LeptOS: a flat equalizer gives the same file" 0 $?
check "on LeptOS: A2 an octave up is A3" "note=A octave=3" "$(part octave | grep = | tail -n 2 | tr '\n' ' ' | sed 's/ $//')"
check "on LeptOS: forward sends from where it is on" "144000 0" "$(python3 -I - "$ROOT/tmp" <<'P'
import struct, sys, wave
s = wave.open(sys.argv[1] + "/sent.wav"); q = wave.open(sys.argv[1] + "/quiet.wav")
q.readframes(49000)
print(s.getnframes(), max(q.readframes(90000)))
P
)"
echo "live: $(part live | tr '\n' ' ')"
check "on LeptOS: forward writes a file each time it is on" "take-2.wav:96000 take-3.wav:24240 take-4.wav:96000 take.wav:24240" "$(python3 -I - "$ROOT/tmp" <<'P'
import glob, os, sys, wave
print(*["%s:%d" % (os.path.basename(f), wave.open(f).getnframes()) for f in sorted(glob.glob(sys.argv[1] + "/take*") + glob.glob(sys.argv[1] + "/none*"))])
P
)"
cmp -s "$ROOT/tmp/in.wav" "$ROOT/tmp/a1.wav" && cmp -s "$ROOT/tmp/in.wav" "$ROOT/tmp/b.wav"; check "on LeptOS: the splitter gives the same sound twice" 0 $?
check "on LeptOS: the mixer puts them together" "8000 6000" "$(python3 -I - "$ROOT/tmp" <<'P'
import struct, sys, wave
for n in "in", "mixed":
    w = wave.open("%s/%s.wav" % (sys.argv[1], n)); w.readframes(12000)
    d = struct.unpack("<48000h", w.readframes(24000)); print(round(max(d), -2), end=" " if n == "in" else "\n")
P
)"
check "on LeptOS: and is saved" "24000 2 48000 4000" "$(python3 -I - "$ROOT/tmp/saved.wav" <<'P'
import struct, sys, wave
w = wave.open(sys.argv[1]); d = struct.unpack("<%dh" % (w.getnframes() * 2), w.readframes(w.getnframes()))
print(w.getnframes(), w.getnchannels(), w.getframerate(), d[24000])
P
)"
cmp -s "$ROOT/tmp/in.wav" "$ROOT/tmp/same.wav"; check "on LeptOS: boost at 0 dB gives the same file" 0 $?
check "on LeptOS: the bench measures its own tone" "0.0" "$(part tone | grep left= | tail -n 1 | sed 's/left=-*//' | cut -c1-3)"
check "on LeptOS: too loud is muted" "fxrun: muted: far too loud exit 3" "$(part loud | grep -v = | tr '\n' ' ' | sed 's/ $//')"
check "on LeptOS: invalid numbers are muted" "fxrun: muted: invalid numbers exit 3" "$(part invalid | grep -v = | tr '\n' ' ' | sed 's/ $//')"

# Not in the simulator: these need times that mean something, or a process.
"$W/fxrun" build/host/trouble.so "$ROOT/tmp/in.wav" "$W/o.wav" 3:slow=1 > "$W/o" 2>&1; check "too slow is noticed" 3 $?; cat "$W/o"
"$W/fxrun" build/host/bench.so "$ROOT/tmp/in.wav" "$W/o.wav" > "$W/o" 2>&1; check "and others are not called slow" 0 $?
finish
