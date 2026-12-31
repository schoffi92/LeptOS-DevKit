#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# run_tests.sh - ../build.sh test runs it: run_native_tests.sh for what runs
# on this machine, and LeptOS's own fxrun and boardrun with the effects out of
# the packed pedals, in the simulator.
HERE=$(cd "$(dirname "$0")/.." && pwd)
. "$HERE/tools/devkit.sh"
SIM_DK=$DK
. "$SIM_DK/ports/simulator.sh"
cd "$HERE"
JOBS=
job() { "$@" & JOBS="$JOBS $!"; }
done_all() { for j in $JOBS; do wait "$j" || exit 1; done; JOBS=; }
BOARD="src/board.c src/links.c src/shelf.c src/effect.c src/cell.c src/wire.c src/pack.c src/json.c src/guard.c src/wav.c src/record.c"
DK=$DK sh test/run_native_tests.sh > "$W/native" 2>&1; NATIVE=$?
cat "$W/native"
check "all of that" 0 $NATIVE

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
            open("%s/%s.so" % (sys.argv[2], os.path.basename(part)[:-7]), "wb").write(fx.read("lib/leptos-x86_64.so"))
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
    job "$DK/bin/leptos-cc" -std=gnu11 -O2 -Iinclude -Isrc -o "$W/bin/fx-$id" tools/fxrun.c src/guard.c src/wav.c src/record.c src/out.c src/protect.c \
        -Wl,--no-as-needed "build/leptos-x86_64/$id.so" -lgfx -lm
done
job "$DK/bin/leptos-cc" -std=gnu11 -O2 -Iinclude -Isrc -o "$W/bin/sacl-cell" tools/cell.c src/effect.c src/wire.c -Wl,--no-as-needed build/leptos-x86_64/*.so -lm
job "$DK/bin/leptos-cc" -std=gnu11 -O2 -Iinclude -Isrc -o "$W/bin/boards" tools/boardrun.c $BOARD src/out.c src/protect.c \
    -Wl,--no-as-needed build/leptos-x86_64/*.so -lgfx -lz -lm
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

finish
