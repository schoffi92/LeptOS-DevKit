#!/bin/sh
# run_host_tests.sh - micro as the pack has it (the same sources, patch and
# GOOS=leptos), built for this machine under ports/go's host test build
# (tag leptoshost: glibc's layouts, ports/go/test/hostlibc.c as libc.so.2),
# and tried on a screen that does only what LeptOS's Terminal does
# (ports/nano/test/leptos_term.py):
#
#   - micro_pty.py: micro in a pseudo-terminal with TERM=ansi and LANG=C:
#     typing, Delete, End, saving, help, splits, syntax colours, Shift+Right
#     selection, copy and paste, resizing (SIGWINCH), the terminal pane (a
#     pty of micro's own, as creack/pty opens it with openpty); every escape
#     it sends must be one the Terminal knows.
#
#   ./run_host_tests.sh      needs ../build.sh run first; WORK
#                            (default /tmp/leptos-micro-tests)
set -e

HERE=$(cd "$(dirname "$0")" && pwd)
PORT=$(cd "$HERE/.." && pwd)
DK=$(cd "$PORT/../.." && pwd)
GO=$DK/ports/go/upstream/bin/go
W=${WORK:-/tmp/leptos-micro-tests}
[ -x "$GO" ] && [ -d "$PORT/upstream/.git" ] || {
    echo "run_host_tests.sh: run ../build.sh first" >&2; exit 1; }

rm -rf "$W"
mkdir -p "$W/lib"
gcc -O2 -shared -fPIC -o "$W/lib/libc.so.2" "$DK/ports/go/test/hostlibc.c" \
    -Wl,-soname,libc.so.2 -Wl,--no-as-needed -lpthread -lutil -ldl
(cd "$PORT/upstream" && GOTOOLCHAIN=local GOOS=leptos GOARCH=amd64 CGO_ENABLED=0 \
    "$GO" build -mod=vendor -tags leptoshost -ldflags="-I /lib64/ld-linux-x86-64.so.2" \
    -o "$W/micro" ./cmd/micro)
MICRO_ENV="LD_LIBRARY_PATH=$W/lib" python3 "$HERE/micro_pty.py" "$W/micro" "$W/run"
