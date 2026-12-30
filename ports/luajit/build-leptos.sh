#!/bin/sh
# build-leptos.sh - luajit.lapp, built on LeptOS itself (build.sh is for Linux
# and WSL). Run by LeptOS's devkit, with LuaJIT's source unpacked in upstream/
# and patched (ports/README.md). It does what upstream's src/Makefile does for
# x64: two tools, minilua and buildvm, are built first and write the rest.
set -e
. ../leptos.sh
P=${PREFIX:-/apps/luajit}                # LeptOS's devkit install --system: /usr/local
rm -rf build pack luajit.lapp
mkdir -p build pack
check_leptos_cc
printf '#include <sys/mman.h>\nint main(void) { return madvise(0, 0, MADV_DONTNEED); }\n' > build/check.c
leptos-cc -o build/check build/check.c 2> /dev/null || {
    echo "build-leptos.sh: this LeptOS is too old for LuaJIT (no madvise): update it" >&2
    exit 1
}
SRC=$PWD/upstream/src
O="-O2 -w -I$SRC -DLUAJIT_TARGET=LUAJIT_ARCH_x64 -DLJ_ARCH_HASFPU=1 -DLJ_ABI_SOFTFP=0 -DLUAJIT_NO_UNWIND"

leptos-cc -O2 -w -o build/minilua upstream/src/host/minilua.c -lm
cd "$SRC"
cp ../.relver luajit_relver.txt
../../build/minilua host/genversion.lua
../../build/minilua ../dynasm/dynasm.lua -D ENDIAN_LE -D P64 -D JIT -D FFI -D FPU -D HFABI -D NO_UNWIND -D VER= \
    -o host/buildvm_arch.h vm_x64.dasc
cd ../..
for f in buildvm buildvm_asm buildvm_peobj buildvm_lib buildvm_fold; do echo "upstream/src/host/$f.c"; done > build/host.list
compile host build/host.list $O
(cd build/host && leptos-cc -o ../buildvm buildvm.o buildvm_asm.o buildvm_peobj.o buildvm_lib.o buildvm_fold.o)

cd "$SRC"
LIBS="lib_base.c lib_math.c lib_bit.c lib_string.c lib_table.c lib_io.c lib_os.c lib_package.c lib_debug.c lib_jit.c lib_ffi.c lib_buffer.c"
VM=../../build/buildvm
# TinyCC's assembler does not know "@PLT", which only a shared library needs,
# nor all of the debugger's section after the code.
$VM -m elfasm -o vm.S
sed "s/@PLT//; /^[[:space:]]*\.section/,\$d" vm.S > lj_vm.S
for t in bcdef ffdef libdef recdef; do $VM -m $t -o lj_$t.h $LIBS; done
$VM -m vmdef -o jit/vmdef.lua $LIBS
$VM -m folddef -o lj_folddef.h lj_opt_fold.c
cd ../..

for f in upstream/src/lj_*.c upstream/src/lib_*.c; do echo $f; done > build/core.list
compile core build/core.list $O -DLUA_ROOT="\"$P\""
leptos-cc -c -o build/core/lj_vm.o upstream/src/lj_vm.S
sed 's|.*/|build/core/|; s|\.c$|.o|' build/core/list > build/core/objects
echo build/core/lj_vm.o >> build/core/objects
ar rcs build/libluajit.a @build/core/objects
leptos-cc $O -DLUA_ROOT="\"$P\"" -c -o build/luajit.o upstream/src/luajit.c
leptos-cc -rdynamic -o build/luajit build/luajit.o build/libluajit.a -lm

strip -o pack/luajit build/luajit
J=upstream/src/jit
set -- bin/luajit=pack/luajit lib/libluajit-5.1.a=build/libluajit.a
for f in lua.h lualib.h lauxlib.h luaconf.h lua.hpp luajit.h; do set -- "$@" include/luajit-2.1/$f=upstream/src/$f; done
for f in $J/*.lua; do set -- "$@" share/luajit-2.1/jit/${f##*/}=$f; done
mkpack luajit.lapp manifest.json share/luajit-2.1/COPYRIGHT=upstream/COPYRIGHT "$@"
rm -rf pack
