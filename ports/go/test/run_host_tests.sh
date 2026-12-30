#!/bin/sh
# run_host_tests.sh - GOOS=leptos, tried on this machine (Linux or WSL with
# glibc): LeptOS runs only Lua apps in the simulator, so Go's port runs
# here, on glibc, under the build tag leptoshost.
#
# With -tags leptoshost the GOOS=leptos code is the same but for the
# layouts the C library gives it (glibc's signal numbers, sigaction,
# ucontext, termios... in the *_leptoshost* files); test/hostlibc.c makes a
# libc.so.2 of glibc with what LeptOS's libc has and glibc lacks
# (posix_start_dyn, __errno, issetugid...), and the programs are linked
# with glibc's ld.so in place of /lib/ld.so.
#
#   ./run_host_tests.sh           checks/ (16 checks), then the standard
#                                 library's tests (go test -short)
#   ./run_host_tests.sh PKG...    only those packages' tests
#
# Needs ../build.sh run first, and gcc. WORK (default /tmp/leptos-go-tests).
set -e

HERE=$(cd "$(dirname "$0")" && pwd)
PORT=$(cd "$HERE/.." && pwd)
GO=$PORT/upstream/bin/go
W=${WORK:-/tmp/leptos-go-tests}
[ -x "$GO" ] || { echo "run_host_tests.sh: run ../build.sh first" >&2; exit 1; }

rm -rf "$W"
mkdir -p "$W/lib"
gcc -O2 -shared -fPIC -o "$W/lib/libc.so.2" "$HERE/hostlibc.c" -Wl,-soname,libc.so.2 \
    -Wl,--no-as-needed -lpthread -lutil -ldl

export GOOS=leptos GOARCH=amd64 CGO_ENABLED=0
# Programs the tests build and run themselves get the same flags, and
# find libc.so.2.
export GOFLAGS="-tags=leptoshost -ldflags=-I=/lib64/ld-linux-x86-64.so.2"
export LEPTOSHOST_LIB=$W/lib LD_LIBRARY_PATH=$W/lib
fails=0

if [ $# -eq 0 ]; then
    echo "== checks"
    (cd "$HERE/checks" && "$GO" build -o "$W/checks" main.go)
    (cd "$W" && timeout 300 ./checks) || fails=$((fails + 1))
    set -- strings bytes strconv sort fmt bufio regexp unicode/utf8 encoding/json \
        context sync sync/atomic time io io/fs path/filepath os os/exec os/signal \
        os/user net net/http net/url crypto/sha256 crypto/tls compress/gzip \
        archive/tar math/big hash/crc32 errors internal/poll syscall runtime \
        runtime/debug
fi

# What LeptOS lacks, or the host build can't do (see ../README.md):
SKIP='^(TestGetwdDeep|TestGetwdDeepWithPWDSet'           # no *at calls past PATH_MAX
SKIP=$SKIP'|TestRootLinkFrom|TestRootRenameAfterOpen'   # os.Root by name, no openat
SKIP=$SKIP'|TestExecutable|TestExecutableDeleted'       # os.Executable from argv[0]
SKIP=$SKIP'|TestUnixConnReadMsgUnixSCMRightsCloseOnExec|TestPassFD'  # no socketpair
SKIP=$SKIP'|TestDirent|TestDirentRepeat'                # no getdents
SKIP=$SKIP'|TestOpenFileLimit'                          # no getrlimit/setrlimit
SKIP=$SKIP'|TestGdbPython'                              # gdb finds threads by Linux's number; LeptOS has no gdb
SKIP=$SKIP'|TestFakeTime'                               # -tags=faketime replaces leptoshost
SKIP=$SKIP')$'

echo "== go test -short $*"
cd "$W"
"$GO" test -short -count=1 -timeout 900s -skip "$SKIP" \
    -exec "$HERE/go_leptoshost_exec" "$@" || fails=$((fails + 1))
echo "run_host_tests.sh: $fails failed"
exit $fails
