#!/bin/sh
# build.sh - LuaJIT for LeptOS, as a pack (luajit.lapp): the interpreter and
# its JIT compiler, the library and headers to put it in a program of your own.
#
#   ./build.sh            fetch, patch, build: luajit.lapp
#   ./build.sh clean      remove what it made
#
# Needs curl, git, gcc, make and binutils: run it on Linux or in WSL. The pack
# is signed with $PACK_KEY (default ~/.config/leptos/pack.key) if that exists
# (docs/pack_keys.md).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
NAME=luajit
URL=https://github.com/LuaJIT/LuaJIT/archive/b82d612fe6d4d9901e63cb9fb9d7ddd201b03180.tar.gz
SHA256=f3d3ac2702e8fac5e7db30d8ac8092e5180113f769d6f5ae0ac88d1f79c2ae9e
. "$HERE/../port.sh"

build() {
    # The build makes and runs two tools of its own (HOST_CC); they must
    # know the target's kind of system. leptos-cc does not preprocess a
    # header, which is how the Makefile asks about the target: gcc answers.
    arch=$(cd src/src && gcc -D__LeptOS__ -E -dM lj_arch.h | grep -E "define (LJ_|LUAJIT_)")
    set -- make -C src/src -j"$JOBS" BUILDMODE=static TARGET_SYS=LeptOS \
        HOST_CC=gcc HOST_XCFLAGS="-I. -DLUAJIT_OS=LUAJIT_OS_POSIX" \
        TARGET_TESTARCH="$arch" CC="$T/dk/bin/leptos-cc" PREFIX=/apps/luajit
    # The interpreter, which LuaJIT writes itself: assembled by gcc too.
    log vm "$@" lj_vm.S
    gcc -c -o src/src/lj_vm.o src/src/lj_vm.S
    log make "$@" amalg
    mkdir -p pack/bin pack/lib pack/include/luajit-2.1 pack/share/luajit-2.1/jit
    cp src/src/luajit pack/bin/
    cp src/src/libluajit.a pack/lib/libluajit-5.1.a
    (cd src/src && cp lua.h lualib.h lauxlib.h luaconf.h lua.hpp luajit.h "$T/pack/include/luajit-2.1/")
    cp src/src/jit/*.lua pack/share/luajit-2.1/jit/
    cp src/COPYRIGHT pack/share/luajit-2.1/
}
port_main "$@"
