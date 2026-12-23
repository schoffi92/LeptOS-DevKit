#!/bin/sh
# run_host_tests.sh - libuv's test suite on Linux with the LeptOS code paths
# compiled in (__LeptOS__, the poll(2) backend, posix_spawn only, one-way
# stdio pipes, children reaped by polling waitpid, uv_kill on SYS_KILL),
# next to the same suite on unpatched libuv. host_syscalls.c stands in for
# LeptOS's system calls.
#
#   ports/libuv/test/run_host_tests.sh [test ...]
#
# Prints the tests whose result differs between the two builds. Needs gcc,
# cmake and ninja (Linux or WSL); ports/libuv/build.sh must have fetched
# and patched upstream/.
set -e

HERE=$(cd "$(dirname "$0")" && pwd)
PORT=$(cd "$HERE/.." && pwd)
DK=$(cd "$PORT/../.." && pwd)
WORK=${WORK:-$HOME/.cache/leptos-libuv-host}

[ -f "$PORT/upstream/src/unix/leptos.c" ] || {
    echo "run_host_tests.sh: run ports/libuv/build.sh first" >&2; exit 1; }

rm -rf "$WORK"
mkdir -p "$WORK/pristine" "$WORK/leptos"
git -C "$PORT/upstream" archive pristine | tar -x -C "$WORK/pristine"
(cd "$PORT/upstream" && tar --exclude=.git -cf - .) | tar -x -C "$WORK/leptos"

gcc -c -O2 -idirafter "$DK/include" -o "$WORK/host_syscalls.o" "$HERE/host_syscalls.c"
cat > "$WORK/leptos-host.cmake" <<EOF
set(CMAKE_SYSTEM_NAME Generic)
set(LEPTOS TRUE)
set(CMAKE_C_COMPILER gcc)
set(CMAKE_C_FLAGS_INIT "-D_GNU_SOURCE -D__LeptOS__ -DUV__LEPTOS_HOST_TEST -idirafter $DK/include -pthread")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-pthread $WORK/host_syscalls.o")
set(CMAKE_C_STANDARD_LIBRARIES "-ldl -lpthread -lutil")
EOF

cmake -S "$WORK/pristine" -B "$WORK/pristine/build" -G Ninja -DCMAKE_BUILD_TYPE=Debug \
    -DBUILD_TESTING=ON >/dev/null
cmake -S "$WORK/leptos" -B "$WORK/leptos/build" -G Ninja -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_TOOLCHAIN_FILE="$WORK/leptos-host.cmake" -DLIBUV_BUILD_SHARED=OFF \
    -DBUILD_TESTING=ON >/dev/null
ninja -C "$WORK/pristine/build" uv_run_tests_a | grep -E "error|FAILED" || true
ninja -C "$WORK/leptos/build" uv_run_tests_a | grep -E "error|FAILED" || true
[ -x "$WORK/pristine/build/uv_run_tests_a" ] && [ -x "$WORK/leptos/build/uv_run_tests_a" ]

# Each test alone (the runner's own child process), so one hang or crash
# costs only that test.
run() {   # build-dir test -> "ok" / "skip" / "FAIL"
    out=$(cd "$1/.." && UV_TEST_TIMEOUT_MULTIPLIER=2 timeout 120 "$1/uv_run_tests_a" "$2" 2>&1) && r=0 || r=$?
    case "$r:$out" in
        0:*"# SKIP"*|7:*"# SKIP"*) echo skip ;;   # 7: the runner's "skipped"
        0:*) echo ok ;;
        *) echo FAIL ;;
    esac
}

if [ $# -gt 0 ]; then
    tests="$*"
else
    tests=$("$WORK/leptos/build/uv_run_tests_a" --list 2>/dev/null | sed 's/ .*//')
fi

n=0; same=0
for t in $tests; do
    a=$(run "$WORK/pristine/build" "$t")
    b=$(run "$WORK/leptos/build" "$t")
    n=$((n + 1))
    if [ "$a" = "$b" ]; then
        same=$((same + 1))
        [ "$b" = FAIL ] && echo "both fail: $t"
    else
        echo "unpatched $a, LeptOS paths $b: $t"
    fi
done
echo "$n tests, $same alike"
