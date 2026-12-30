#!/bin/sh
# build-leptos.sh [tests] - libuv.lapp, built on LeptOS itself: for programs
# that are built there, libuv's headers and static library in
# /apps/libuv/include and lib. (build.sh, for Linux and WSL, leaves them in
# dist/ instead.) Run by LeptOS's devkit, with libuv's source unpacked in
# upstream/ and patched (ports/README.md). With "tests" also libuv's own test
# suite, build/uv_run_tests, to be run in upstream/.
set -e
. ../leptos.sh
TESTS=$1
P=${PREFIX:-/apps/libuv}                # LeptOS's devkit install --system: /usr/local
rm -rf build pack libuv.lapp
mkdir -p build pack
check_leptos_cc
U=$PWD/upstream

# gcc's header, which TinyCC does not have
mkdir -p build/compat
cat > build/compat/cpuid.h <<'C'
#define leptos_cpuid(leaf, a, b, c, d) \
    __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "0"(leaf), "2"(0))
static inline int __get_cpuid(unsigned leaf, unsigned *a, unsigned *b, unsigned *c, unsigned *d)
{
    unsigned max, x, y, z;
    leptos_cpuid(leaf & 0x80000000u, max, x, y, z);
    if (max < leaf)
        return 0;
    leptos_cpuid(leaf, *a, *b, *c, *d);
    return 1;
}
C

for f in fs-poll idna inet random strscpy strtok thread-common threadpool timer uv-common \
         uv-data-getter-setters version unix/async unix/core unix/dl unix/fs unix/getaddrinfo \
         unix/getnameinfo unix/leptos unix/loop-watcher unix/loop unix/no-fsevents unix/pipe \
         unix/poll unix/posix-hrtime unix/posix-poll unix/process unix/random-devurandom \
         unix/random-getentropy unix/signal unix/stream unix/tcp unix/thread unix/tty unix/udp; do
    echo "upstream/src/$f.c"
done > build/uv.list
# LeptOS's libc declares ttyname_r, and has only ttyname.
cat > build/ttyname_r.c <<'C'
#include <errno.h>
#include <string.h>
#include <unistd.h>

int ttyname_r(int fd, char *buf, size_t size)
{
    char *name = ttyname(fd);
    if (!name)
        return errno;
    if (strlen(name) >= size)
        return ERANGE;
    strcpy(buf, name);
    return 0;
}
C
echo build/ttyname_r.c >> build/uv.list
set -- -O2 -w -DNDEBUG -D_FILE_OFFSET_BITS=64 -D_LARGEFILE_SOURCE -I"$U/include" -I"$U/src" \
    -I"$U/src/unix/leptos-include" -I"$PWD/build/compat"
compile uv build/uv.list "$@"
archive libuv.a uv

if [ "$TESTS" = tests ]; then
    for f in upstream/test/*.c; do
        case $f in */run-benchmarks.c|*/runner-win.c|*/appcontainer.c|*/win*.c) ;; *) echo "$f" ;; esac
    done > build/tests.list
    compile tests build/tests.list "$@"
    archive libtests.a tests
    leptos-cc -o build/uv_run_tests build/tests/run-tests.o build/libtests.a build/libuv.a
fi

# An app pack starts a program: this one says that libuv works.
cat > build/uvinfo.c <<'C'
#include <stdio.h>
#include <uv.h>

const size_t posix_stack_size = 256 * 1024;

int main(void)
{
    uv_utsname_t u;
    int e = uv_loop_close(uv_default_loop());
    if (!e)
        e = uv_os_uname(&u);
    if (e) {
        fprintf(stderr, "uvinfo: %s\n", uv_strerror(e));
        return 1;
    }
    printf("libuv %s on %s %s\n", uv_version_string(), u.sysname, u.release);
    return 0;
}
C
leptos-cc -I"$U/include" -o build/uvinfo build/uvinfo.c build/libuv.a
strip -o pack/uvinfo build/uvinfo

printf '%s\n' "prefix=$P" 'libdir=${prefix}/lib' 'includedir=${prefix}/include' '' 'Name: libuv' \
    'Description: multi-platform support library with a focus on asynchronous I/O' 'Version: 1.53.0' \
    'Libs: -L${libdir} -luv' 'Cflags: -I${includedir}' > pack/libuv.pc
set --
for f in uv.h uv/errno.h uv/posix.h uv/threadpool.h uv/unix.h uv/version.h; do
    set -- "$@" "include/$f=upstream/include/$f"
done
mkpack libuv.lapp manifest-leptos.json bin/uvinfo=pack/uvinfo "$@" lib/libuv.a=build/libuv.a lib/pkgconfig/libuv.pc=pack/libuv.pc \
    share/doc/libuv/LICENSE=LICENSE share/doc/libuv/LICENSE-extra=upstream/LICENSE-extra
rm -rf pack
