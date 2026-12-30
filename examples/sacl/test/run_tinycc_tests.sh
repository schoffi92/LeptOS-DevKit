#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# run_tinycc_tests.sh - ../build-leptos.sh in the devkit's simulator, with the
# TinyCC that LeptOS has (the devkit's libtcc.so); then the boards with what it
# made, which must sound like what GCC made. After ../build.sh.
#
#   TINYCC=/path/to/tinycc test/run_tinycc_tests.sh [KEEP]
#
# TINYCC is TinyCC's source (https://repo.or.cz/tinycc.git, branch mob): its
# headers and the helpers it links into programs are on LeptOS's drive, but not
# in the devkit. KEEP is a folder for the window and sacl-cell as TinyCC makes
# them: PROGRAMS=KEEP test/run_window_tests.sh tests those.
[ -f "$TINYCC/lib/libtcc1.c" ] || { echo "set TINYCC to TinyCC's source" >&2; exit 1; }
MINE=$(cd "$(dirname "$0")/.." && pwd)
. "$MINE/tools/devkit.sh"
SIM_DK=$DK
HERE=$(mktemp -d); mkdir -p "$HERE/build/bin"
"$DK/bin/leptos-cc" -O2 -o "$HERE/build/bin/tcc" "$MINE/test/tcc.c" || exit 1
. "$SIM_DK/ports/simulator.sh"
trap 'rm -rf "${W:?}" "${HERE:?}"' EXIT
for f in "$DK"/lib/*.so; do cp -L "$f" "$W/lib/"; n=$(readelf -d "$f" | sed -n 's/.*soname: \[\(.*\)\]/\1/p'); [ -z "$n" ] || cp -L "$f" "$W/lib/$n"; done
mkdir -p "$ROOT"/usr/lib/tcc "$ROOT/usr/include" "$ROOT/lib" "$ROOT/tmp/b" "$ROOT/tmp/rt"
cp -r "$TINYCC/include" "$ROOT/usr/lib/tcc/"; cp -rL "$DK"/include/* "$ROOT/usr/include/"
cp "$W"/lib/*.so* "$ROOT/lib/"; cp "$DK"/lib/crt*.o "$ROOT/lib/"; cp "$DK"/lib/crt*.o "$ROOT/usr/lib/"
cp "$TINYCC"/lib/*.[chS] "$ROOT/tmp/rt/"
# (LeptOS's own helpers: the devkit's docs/tinycc.md)
cat > "$ROOT/tmp/rt/leptos_rt.c" <<'C'
unsigned short __builtin_bswap16(unsigned short v) { return v >> 8 | v << 8; }
unsigned __builtin_bswap32(unsigned v) { return v >> 24 | (v >> 8 & 0xff00) | (v << 8 & 0xff0000) | v << 24; }
unsigned long long __builtin_bswap64(unsigned long long v) { return (unsigned long long)__builtin_bswap32(v) << 32 | __builtin_bswap32(v >> 32); }
int __builtin_signbit(double v) { return *(long *)&v < 0; }
C
RT="libtcc1.c stdatomic.c builtin.c dsohandle.c atomic.S alloca.S leptos_rt.c"
{ echo "cd /tmp/rt"; for f in $RT; do echo "\$R/tcc -fPIC -c -o ${f%.*}.o $f || echo FAILED"; done; } | simulate
check "TinyCC's helpers" 0 "$(grep -c FAILED "$W/out")"
ar rcs "$ROOT/usr/lib/tcc/libtcc1.a" "$ROOT"/tmp/rt/*.o

cd "$MINE"
cp -r src app tools include pedals boards test LICENSE LICENSE.LGPL "$ROOT/tmp/b/"; rm -f "$ROOT"/tmp/b/pedals/*/*.sacl*
# A LeptOS program is started by leptrun here; and there is no strip, no mkpack.
sed -e "s#^\( *\)leptos-cc #\1leptrun $W/lib $W/bin/tcc #" -e 's#^\( *\)strip -o \([^ ]*\) \(.*\)#\1cp \3 \2#' \
    -e 's#^mkpack \([^ ]*\) .*#echo "mkpack \1: $\# files"; [ $\# -lt 60 ]#' build-leptos.sh > "$ROOT/tmp/b/build-leptos.sh"
# (leptrun wants the program's path on this machine.)
cat > "$ROOT/tmp/run" <<L
P=\$1; shift
case \$P in /*) ;; *) P=\$PWD/\$P ;; esac
exec leptrun $W/lib $ROOT\$P "\$@"
L
# The simulator opens only libraries a program was linked with, and in one folder.
for P in pedals/*/; do I=$(. tools/sources.sh; id "$P"); ln -s "$ROOT/tmp/b/build/leptos-x86_64/$I.so" "$W/lib/$I.so"; done
cat > "$W/go" <<L
cd /tmp/b; export RUN="sh /tmp/run" LINKED="$(for i in $(. tools/sources.sh; for p in pedals/*; do id $p; done); do echo "build/leptos-x86_64/$i.so"; done | tr "\n" " ")"; sh build-leptos.sh test; echo "build \$?"
. tools/sources.sh
T="leptrun $W/lib $W/bin/tcc -std=gnu11 -D_POSIX_TIMERS=200809L -D_POSIX_MONOTONIC_CLOCK=200809L -Iinclude -Isrc"
\$T -o build/boards tools/boardrun.c \$ENGINE \$OUT -lgfx -lz build/leptos-x86_64/*.so; \$T -o build/sacl-cell \$CELL build/leptos-x86_64/*.so; echo "linked \$?"
L
LIMIT=400 simulate < "$W/go"
B=$ROOT/tmp/b/build
check "build-leptos.sh, with TinyCC" "build 0 linked 0" "$(grep "^build [0-9]\|^linked" "$W/out" | tr '\n' ' ' | sed 's/ $//')"
grep "^PASS\|^FAIL" "$W/out"; check "SACL's own tests there" "all tests pass" "$(grep "^all tests\|tests FAILED" "$W/out")"
check "without a warning in SACL" "" "$(grep "warning\|error" "$W/out" | grep -v "MAX redefined")"
check "all pedals are packed" "$(ls -d pedals/*/ | wc -l)" "$(ls "$ROOT"/tmp/b/pedals/*/*.saclpedal | wc -l)"
check "and good ZIP files" "" "$(python3 -I - "$ROOT"/tmp/b/pedals/*/*.saclpedal "$MINE" <<'P'
import glob, io, os, sys, zipfile
for f in sys.argv[1:-1]:                # the same as pack_pedal.py's, but for the other systems' effects
    ours = glob.glob(sys.argv[-1] + "/pedals/*/" + os.path.basename(f))[0]
    a, b = zipfile.ZipFile(f), zipfile.ZipFile(ours)
    if a.testzip() or sorted(a.namelist()) != sorted(b.namelist()): print(f, "is not as", ours, a.namelist(), b.namelist())
    for n in a.namelist():
        if not n.endswith(".saclfx"):
            if a.read(n) != b.read(n): print(f, n, "differs")
            continue
        x, y = (zipfile.ZipFile(io.BytesIO(z.read(n))) for z in (a, b))
        if x.testzip() or [m for m in x.namelist() if not m.startswith("lib/")] != [m for m in y.namelist() if not m.startswith("lib/")] or "lib/leptos-x86_64.so" not in x.namelist(): print(f, n, x.namelist(), y.namelist())
P
)"
[ -z "$1" ] || { mkdir -p "$1"; cp "$B/bin/sacl" "$1/sacl"; cp "$B/sacl-cell" "$1/sacl-cell"; cp "$B"/leptos-x86_64/*.so "$1/"; }

# The boards, with TinyCC's program, effects and packs, and with GCC's.
mkdir "$W/gcc" "$W/gcclib"; cp -L "$W"/lib/* "$W/gcclib/"
cp --remove-destination "$B"/leptos-x86_64/*.so "$W/lib/"; cp build/leptos-x86_64/*.so "$W/gcclib/"
cp "$B/boards" "$B/sacl-cell" "$W/bin/"; cp "$B/sacl-cell" "$ROOT/bin/"
"$DK/bin/leptos-cc" -std=gnu11 -O2 -Iinclude -Isrc -o "$W/gcc/boards" tools/boardrun.c $(. tools/sources.sh; echo $ENGINE $OUT) -Wl,--no-as-needed build/leptos-x86_64/*.so -lgfx -lz
mkdir "$W/less"; cp "$W"/lib/* "$W/less/"; rm "$W/less/eq.so"
mkdir "$ROOT/tmp/p"; cp "$ROOT"/tmp/b/pedals/*/*.saclpedal "$ROOT/tmp/p/"; cp boards/*.saclboard "$ROOT/tmp/"
python3 -I - "$ROOT/tmp" <<'P'
import math, struct, sys, wave
def write(name, seconds, f):
    w = wave.open(sys.argv[1] + name, "wb"); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
    w.writeframes(b"".join(struct.pack("<h", int(f(i))) * 2 for i in range(48000 * seconds)))
write("/in.wav", 4, lambda i: 9000 * math.sin(i * math.tau * 196 / 48000) * math.exp(-(i % 24000) / 9000))     # plucked
write("/long.wav", 30, lambda i: 9000 * math.sin(i * math.tau * 196 / 48000))
P
{ for b in two-ways voice guitar; do
    echo "\$R/boards --linked /tmp/p /tmp/$b.saclboard /tmp/in.wav /tmp/t-$b.wav; echo \"ran \$?\""
    echo "leptrun $W/gcclib $W/gcc/boards --linked /tmp/p /tmp/$b.saclboard /tmp/in.wav /tmp/g-$b.wav; echo \"ran \$?\""
  done
  echo "\$R/boards --linked --cells /bin/sacl-cell /tmp/p /tmp/two-ways.saclboard /tmp/in.wav /tmp/cells.wav; echo \"ran \$?\""
  echo "echo '== crash'; \$R/boards --linked --cells /bin/sacl-cell /tmp/p /tmp/two-ways.saclboard /tmp/in.wav /tmp/x.wav 0.2:+trouble 0.5:trouble.trouble.crash=1; echo \"exit \$?\""
  echo "echo '== stuck'; \$R/boards --linked --cells /bin/sacl-cell /tmp/p /tmp/two-ways.saclboard /tmp/in.wav /tmp/x.wav 0.2:+trouble 0.5:trouble.trouble.stuck=1; echo \"exit \$?\""
  echo ": > /tmp/t0; \$R/boards --linked /tmp/p /tmp/guitar.saclboard /tmp/long.wav /tmp/x.wav; : > /tmp/t1; leptrun $W/gcclib $W/gcc/boards --linked /tmp/p /tmp/guitar.saclboard /tmp/long.wav /tmp/x.wav; : > /tmp/t2"
  # That it is TinyCC's effects that run: without one of them, it does not.
  echo "echo '== without'; leptrun $W/less $W/bin/boards --linked /tmp/p /tmp/guitar.saclboard /tmp/in.wav /tmp/x.wav; echo \"exit \$?\"; leptrun $W/gcclib $W/gcc/boards --linked /tmp/p /tmp/guitar.saclboard /tmp/in.wav /tmp/x.wav; echo \"exit \$?\""
} | simulate
check "the boards run" "7" "$(grep -c "^ran 0" "$W/out")"
check "in processes of their own, the same sound" 0 "$(cmp "$ROOT/tmp/cells.wav" "$ROOT/tmp/t-two-ways.wav" > /dev/null 2>&1; echo $?)"
check "one crashes, the board goes on" "exit 3" "$(part crash | tail -n 1)"
check "one gets stuck, the board goes on" "exit 3" "$(part stuck | tail -n 1)"
for b in two-ways voice guitar; do
    python3 -I - "$ROOT/tmp" $b > "$W/o" <<'P'
import struct, sys, wave
def read(p): w = wave.open(p); return struct.unpack("<%dh" % (w.getnframes() * 2), w.readframes(w.getnframes()))
a, b = read("%s/t-%s.wav" % tuple(sys.argv[1:])), read("%s/g-%s.wav" % tuple(sys.argv[1:]))
most = max(abs(x - y) for x, y in zip(a, b))
print("%s: at most %d of 32768 apart, the loudest is %d" % (sys.argv[2], most, max(map(abs, a))))
sys.exit(len(a) != len(b) or most > 3 or max(map(abs, a)) < 1000)
P
    check "the board $b sounds as with GCC" 0 $?; cat "$W/o"
done
cmp -s "$W/lib/boost.so" "$W/gcclib/boost.so"; check "the two are not the same effects" 1 $?
check "and each program has its own" "no yes" "$(part without | grep "^exit" | sed 's/exit 0/yes/; s/exit .*/no/' | tr '\n' ' ' | sed 's/ $//')"
stat -c %.9Y "$ROOT/tmp/t0" "$ROOT/tmp/t1" "$ROOT/tmp/t2" | tr '\n' ' ' | awk '{ printf "30 s of sound through the board guitar: %.2f s with TinyCC, %.2f s with GCC\n", $2 - $1, $3 - $2 }'
[ $bad = 0 ] || tail -60 "$W/out"
finish
