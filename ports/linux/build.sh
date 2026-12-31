#!/bin/sh
# build.sh - Linux in a window, as a pack for LeptOS (linux.lapp): the
# program, a kernel, the agent that runs in it, and Alpine Linux.
#
#   ./build.sh            fetch, build: linux.lapp
#   ./build.sh tests      the same, and what test/run_host_tests.sh needs
#   ./build.sh clean      remove what it made
#
# Needs curl, gcc, make, flex, bison, bc, cpio, python3, e2fsprogs and the
# headers of libelf (for the tests, zlib's too): run it on Linux or in WSL. The downloads are 160 MB. The
# pack is signed with $PACK_KEY (default ~/.config/leptos/pack.key) if that
# exists (docs/pack_keys.md).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
NAME=linux
VERSION=6.18.71
URL=https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-$VERSION.tar.xz
SHA256=d11c81147c62c5e79497a5b21c53e157cc76ffca768b677f52d8433664896536
ALPINE_URL=https://dl-cdn.alpinelinux.org/alpine/v3.25/releases/x86_64/alpine-minirootfs-3.25.1-x86_64.tar.gz
ALPINE_SHA256=b1382140c8e6c1b83d2aa7a1e2f1ea96d049110e9e75f79ea64af63ec0fa5a53
MUSL_URL=https://musl.libc.org/releases/musl-1.2.5.tar.gz
MUSL_SHA256=a9a118bbe84d8764da0ea0d28b3ab3fae8477fc7e4085d90102b8596fc7c75e4
. "$HERE/../port.sh"
TESTS=; [ "$1" != tests ] || TESTS=1

get() {     # FILE URL SHA256
    echo "$3  $SRC/$1" | sha256sum -c --status 2> /dev/null && return
    curl -fsSL -o "$SRC/$1" "$2"
    echo "$3  $SRC/$1" | sha256sum -c --quiet
}

# Nothing of this computer in it: no names, folders or time.
kernel() {      # FOLDER CONFIG
    mkdir "$1"
    set -- "$1" -C src O="$T/$1" KBUILD_BUILD_USER=devkit KBUILD_BUILD_HOST=leptos \
        KBUILD_BUILD_TIMESTAMP="2026-01-01" KCONFIG_ALLCONFIG="$2"
    _k=$1; shift
    log "$_k-config" make "$@" allnoconfig
    log "$_k" make "$@" -j "$JOBS" bzImage
}

agent() {
    mkdir musl-src; tar -xzf "$SRC/musl.tar.gz" -C musl-src --strip-components=1
    (cd musl-src && log musl-configure ./configure --prefix="$T/musl" --disable-shared && log musl make -j "$JOBS" install)
    mkdir guest; cp "$HERE/guest/init.c" guest/; cp "$HERE/proto.h" .
    log agent musl/bin/musl-gcc -static -O2 -Wall -Wextra -o init guest/init.c
    strip init
    log guest sh "$HERE/mkguest.sh" "$SRC/alpine.tar.gz" "$T/init" "$T/pack/share/linux"
}

tests() {
    mkdir -p "$HERE/build/test" uapi inc/rat test
    cat "$HERE/kernel.config" "$HERE/test/outer.config" > outer.config
    kernel outer "$T/outer.config"
    log headers make -C src O="$T/outer" INSTALL_HDR_PATH="$T/uapi" headers_install
    cp dk/include/leptos/hvm.h inc/; cp dk/include/rat/hvm.h inc/rat/
    cp "$HERE"/test/*.c test/
    O=$HERE/build/test
    log test-linux gcc -O2 -g -Wall -Wextra -Iinc -Iuapi/include -static -o "$O/linux" *.c test/hvm_kvm.c -lz -lpthread
    log ptyrun gcc -O2 -static -o "$O/ptyrun" test/ptyrun.c -lutil
    log nettest musl/bin/musl-gcc -O2 -Wall -Wextra -static -o "$O/nettest" test/nettest.c -lpthread
    for s in address,undefined thread; do
        log "netfuzz-${s%,*}" gcc -O1 -g -Wall -Wextra -fsanitize="$s" -fno-sanitize-recover -o "$O/netfuzz-${s%,*}" test/netfuzz.c netsys.c -lpthread
        log "hosttest-${s%,*}" gcc -O1 -g -Wall -Wextra -fsanitize="$s" -fno-sanitize-recover -o "$O/hosttest-${s%,*}" test/hosttest.c -lpthread
    done
    log disktest gcc -O2 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover -o "$O/disktest" test/disktest.c disk.c
    log filestest gcc -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover -o "$O/filestest" test/filestest.c -lpthread
    cp outer/arch/x86/boot/bzImage "$O/outer-kernel"
    cp "$SRC/alpine.tar.gz" "$O/"
}

build() {
    get alpine.tar.gz "$ALPINE_URL" "$ALPINE_SHA256"
    get musl.tar.gz "$MUSL_URL" "$MUSL_SHA256"
    mkdir -p pack/bin pack/share/linux pack/share/doc/linux
    cp "$HERE"/*.[ch] .
    agent
    kernel kernel "$HERE/kernel.config"
    cp kernel/arch/x86/boot/bzImage pack/share/linux/kernel
    cp "$HERE/LICENSE" "$HERE/SOURCES" pack/share/doc/linux/
    cp src/LICENSES/preferred/GPL-2.0 pack/share/doc/linux/COPYING.kernel
    cp musl-src/COPYRIGHT pack/share/doc/linux/COPYRIGHT.musl
    if [ -n "$TESTS" ]; then
        mkdir -p "$HERE/build/share"; cp -r pack/share/linux "$HERE/build/share/"
        tests
    fi
    # Last: it needs a lib/ with hvm_* in its libc.
    log linux "$T/dk/bin/leptos-cc" -O2 -Wall -Wextra -o linux *.c -lz
    strip -o pack/bin/linux linux
}
port_main "$@"
