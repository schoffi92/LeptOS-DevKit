#!/bin/bash
# run_leptos_tests.sh - the pack's clang, lld and tools with LeptOS's own C
# library, in the simulator on Linux or WSL (../build.sh first): they compile
# and link programs, and those run there too. In five simulators at once.
# A program that starts another reads all of its file, 94 MB, which takes the
# simulator ten seconds: so most checks start bin/llvm themselves, and compile
# and link apart (clang then compiles without starting itself again).
HERE=$(cd "$(dirname "$0")/.." && pwd)
DK=$(cd "$HERE/../.." && pwd)
K=$HERE/build/pack
[ -f "$K/bin/llvm" ] || { echo "run $HERE/build.sh first" >&2; exit 1; }
if [ -z "$PART" ]; then
    export CN; CN=$(mktemp -d)
    trap 'rm -rf "${CN:?}"' EXIT
    mkdir "$CN/inc" "$CN/lib"; ln -s "$DK/include/rat" "$CN/inc/rat"
    gcc -O2 -w -fno-stack-protector -static-pie -I"$CN/inc" -o "$CN/leptrun" "$DK/ports/vnc/test/leptrun.c" || exit 1
    cp -rL "$K" "$CN/pk"; chmod +x "$CN"/pk/bin/*
    cp -L "$DK"/lib/libc.so* "$DK"/lib/libz.so* "$CN/lib/"
    [ -e "$CN/lib/libz.so.1" ] || cp "$CN/lib/libz.so" "$CN/lib/libz.so.1"
    mkdir -p "$CN/sys/include" "$CN/sys/lib"
    (cd "$DK/include" && tar -cf - --exclude=./c++ .) | tar -xf - -C "$CN/sys/include"
    cp -L "$DK"/lib/*.so "$CN/sys/lib/"; cp "$DK/lib/crt1.o" "$CN/sys/"
    for i in c lto cpp tools archive; do PART=$i bash "$0" > "$CN/$i.txt" 2>&1 || touch "$CN/failed" & done
    wait; cat "$CN"/{c,lto,cpp,tools,archive}.txt
    [ ! -e "$CN/failed" ]; exit
fi
W=$CN/$PART; mkdir "$W"
good=0 bad=0
check() {
    if [ "$2" = "$3" ]; then good=$((good + 1)); echo "PASS $1"
    else bad=$((bad + 1)); echo "FAIL $1"; diff <(echo "$2") <(echo "$3") | head -20; fi
}
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy LEPTOS_SIM_STATE=$W/sim
"$DK/bin/leptos-sim" --fresh -- true > /dev/null 2>&1
ROOT=$W/sim/root
cp "$CN/leptrun" "$ROOT/bin/"
# LeptOS's own headers and libraries, where the system has them; and the pack
# by the same name inside the simulator and outside.
mkdir -p "$ROOT/usr/include" "$ROOT/usr/lib" "$ROOT/lib" "$ROOT$CN" "$ROOT/tmp/home"
cp -r "$CN/sys/include/." "$ROOT/usr/include/"; cp "$CN"/sys/lib/* "$ROOT/lib/"; cp "$CN/sys/crt1.o" "$ROOT/usr/lib/"
cp -r "$CN/pk" "$ROOT$CN/pk"
D=$ROOT/tmp/t; mkdir "$D"
simulate() {
    { echo "L=\"leptrun $CN/lib\"; B=$CN/pk/bin; C=\"\$L \$B/llvm clang\"; T=\"\$L \$B/llvm\"; export HOME=/tmp/home; cd /tmp/t"; cat; } > "$ROOT/tmp/go.sh"
    timeout 280 "$DK/bin/leptos-sim" -- sh /tmp/go.sh > "$W/out" 2>&1
}
part() { awk -v n="== $1" '/^== /{on = $0 == n; next} on' "$W/out"; }
# The programs it made, run the same way: from outside, by name.
run() {
    { for p; do cp "$D/$p" "$W/$p" 2> /dev/null; echo "echo '== run $p'; leptrun $CN/lib $W/$p; echo \$?"; done; } > "$ROOT/tmp/go2.sh"
    timeout 60 "$DK/bin/leptos-sim" -- sh /tmp/go2.sh >> "$W/out" 2>&1
}

case $PART in
c|lto)
    cat > "$D/a.c" <<'C'
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <zlib.h>
int twice(int);
int main(void)
{
    long double l = 1.5L; __int128 q = (__int128)7 << 90;
    printf("clang %d sqrt %.4f twice %d crc %lx ld %.2Lf q %lld\n", __clang_major__, sqrt(2 * l - 1), twice(21),
           crc32(0, (const Bytef *)"abc", 3), l * l, (long long)(q / ((__int128)3 << 80)));
    return 3;
}
C
    printf 'int twice(int x) { return 2 * x; }\n' > "$D/t.c"
    printf '.globl five\nfive: mov $5, %%eax\nret\n' > "$D/five.S"
    printf '#include <SDL2/SDL.h>\n#include <gfx.h>\n#include <immintrin.h>\nint x = SDL_MAJOR_VERSION;\n__m128 add(__m128 a, __m128 b) { return _mm_add_ps(a, b); }\n' > "$D/sdl.c"
    printf 'int main(void) { return y; }\n' > "$D/bad.c"
    printf 'int nowhere(void); int main(void) { return nowhere(); }\n' > "$D/undef.c"
    out="clang 23 sqrt 1.4142 twice 42 crc 352441c2 ld 2.25 q 2389
3"
    if [ $PART = lto ]; then
        simulate <<'S'
echo "== objects"; $C -O2 -flto -c a.c t.c; echo $?
echo "== lto"; $C -flto -o lto a.o t.o -lz; echo $?
echo "== undef"; $C -c undef.c; $C undef.o; echo $?
echo "== end"
S
        run lto
        check "link-time optimization" "0 0 $out" "$(part objects | tail -1) $(part lto) $(part 'run lto')"
        check "a function that is nowhere" "1 1" "$(part undef | grep -c 'undefined symbol: nowhere') $(part undef | tail -1)"
    else
        simulate <<'S'
echo "== version"; $C --version
echo "== c"; $L $B/clang -O2 -Wall -o a a.c t.c -lz -lm; echo $?
echo "== again"; $C -c -g -O0 t.c; echo $?
echo "== asm"; $C -c five.S; echo $?
echo "== sdl"; $C -c -msse2 sdl.c; echo $?
echo "== bad"; $C -c bad.c; echo $?
echo "== end"
S
        run a
        check "--version" "clang version 23.1.8 x86_64-unknown-leptos" "$(part version | sed -n 's/^clang version/&/p; s/^Target: //p' | xargs)"
        check "the headers are unpacked once" 1 "$(grep -c 'unpacking its headers' "$W/out")"
        check "C in one go: clang starts itself and lld" 0 "$(part c | tail -1)"
        check "it runs" "$out" "$(part 'run a')"
        check "-c -g, assembly, SDL's and the intrinsics' headers" "0 0 0" "$(part again) $(part asm) $(part sdl)"
        check "an error in the source" "1 1" "$(part bad | grep -c "bad.c:1:.*undeclared identifier 'y'") $(part bad | tail -1)"
    fi
    ;;
cpp)
    cat > "$D/b.cpp" <<'C'
#include <algorithm>
#include <format>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
struct T { std::string s; ~T() { std::cout << "gone " << s << std::endl; } };
int main() {
  std::map<std::string, int> m{{"a", 1}, {"b", 2}};
  std::vector<int> v{3, 1, 2}; std::ranges::sort(v);
  for (auto &[k, n] : m) std::cout << std::format("{}={} ", k, n);
  std::cout << v[0] << v[1] << v[2] << std::endl;
  std::thread([] { thread_local T t{"thread"}; std::cout << t.s << std::endl; }).join();
  try { throw std::runtime_error("thrown"); } catch (std::exception &e) { std::cout << e.what() << std::endl; }
  std::ofstream("/tmp/written") << std::format("{:.3f}", 3.14159); std::string s; std::ifstream("/tmp/written") >> s;
  std::cout << s << std::endl;
}
C
    printf '#include <cstdio>\nstruct B { virtual ~B() {} virtual int f() = 0; }; struct C : B { int f() override { return 7; } };\nint main() { B *b = new C; std::printf("%%d %%d\\n", dynamic_cast<C *>(b) != nullptr, b->f()); delete b; }\n' > "$D/v.cpp"
    simulate <<'S'
echo "== cpp"; $T clang++ -std=c++23 -O1 -c b.cpp && $T clang++ -o b b.o; echo $?
echo "== v"; $T clang++ -c v.cpp && $L $B/clang++ -o v v.o; echo $?
echo "== end"
S
    run b v
    check "C++23 with libc++" 0 "$(part cpp | tail -1)"
    check "it runs: format, ranges, threads, exceptions, files" "a=1 b=2 123
thread
gone thread
thrown
3.142
0" "$(part 'run b')"
    check "classes and dynamic_cast" "0 1 7 0" "$(part v) $(part 'run v' | xargs)"
    ;;
tools|archive)
    for i in $(seq 80); do echo "int f$i(void) { return $i; }" > "$D/source_with_a_long_name_$i.c"; done
    { for i in $(seq 80); do echo "int f$i(void);"; done; echo '#include <stdio.h>'; echo 'int main(void) { int n = 0;'; for i in $(seq 80); do echo "n += f$i();"; done; echo 'printf("%d\n", n); }'; } > "$D/main.c"
    # The devkit's own compiler makes most of the objects: they fit together.
    (cd "$D" && "$DK/bin/leptos-clang" -O1 -c source_with*.c && ls source_with*.o > objects
     for i in 1 2 3 4; do rm "source_with_a_long_name_$i.o"; echo "source_with_a_long_name_$i.c"; done > names)
    if [ $PART = tools ]; then
        simulate <<'S'
echo "== many"; $C -c @names; echo $?
echo "== objects"; ls | grep -c "^source.*o$"
echo "== link"; $C -c main.c; $C -o many main.o @objects; echo $?
echo "== strip"; $T llvm-strip -o stripped many; echo $?; $T llvm-readelf -S stripped | grep -c symtab; $L $B/llvm-strip many; echo $?
echo "== end"
S
        run many stripped
        check "sources from a response file" "0 80" "$(part many | tail -1) $(part objects | xargs)"
        check "80 objects linked (LeptOS starts a program with 64 arguments at most)" "0 3240 0" "$(part link) $(part 'run many' | xargs)"
        check "llvm-strip" "0 0 0 3240 0" "$(part strip | xargs) $(part 'run stripped' | xargs)"
        check "what it stripped in place still starts" yes "$([ -x "$D/many" ] && echo yes)"
    else
        rm "$D"/source_with_a_long_name_[1-4].c
        (cd "$D" && printf 'int f%d(void) { return %d; }\n' 1 1 2 2 3 3 4 4 > four.c && "$DK/bin/leptos-clang" -O1 -c four.c && echo four.o >> objects && sed -i "/_name_[1-4].o/d" objects)
        simulate <<'S'
echo "== ar"; $T llvm-ar rcs libf.a @objects; echo $?; $T llvm-ar t libf.a | wc -l
echo "== nm"; $T llvm-nm libf.a | grep -c ' T f'
echo "== lib"; $C -c main.c; $C -o viaar main.o -L. -lf; echo $?
echo "== dump"; $T llvm-objdump -d source_with_a_long_name_7.o | grep -c 'movl.*\$0x7, %eax'
echo "== end"
S
        run viaar
        check "llvm-ar, llvm-nm" "0 77 80" "$(part ar | xargs) $(part nm)"
        check "linked from the library" "0 3240 0" "$(part lib | tail -1) $(part 'run viaar' | xargs)"
        check "llvm-objdump" 1 "$(part dump)"
    fi
    ;;
esac
[ $bad = 0 ] || tail -c 5000 "$W/out"
echo "$good checks passed, $bad failed"; [ $bad = 0 ]
