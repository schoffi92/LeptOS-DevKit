#!/bin/sh
# run_host_tests.sh - make's own test suite, run on this machine (Linux or
# WSL) with leptos.patch and what LeptOS lacks taken away: configure is told
# there is no pselect or confstr, as on LeptOS, so make waits for job
# tokens with read() and SIGCHLD and looks in /bin when there is no PATH.
# It runs commands with posix_spawn, as on LeptOS.
#
#   ./run_host_tests.sh          build into $WORK, run every test
#
# WORK (default: /tmp/leptos-make-tests) must be in Linux's own file
# system: under /mnt, WSL's clock skew between the two fails timestamp tests.
#
# Needs curl, gcc, perl. Expect one failure, features/exec (3 tests): it
# fails the same way without the patch, whenever make runs commands with
# posix_spawn on Linux.
set -e

VERSION=4.4.1
HERE=$(cd "$(dirname "$0")" && pwd)
B=${WORK:-/tmp/leptos-make-tests}

rm -rf "$B"
mkdir -p "$B/src"
curl -fsSL "https://ftp.gnu.org/gnu/make/make-$VERSION.tar.gz" \
    | tar -xz -C "$B/src" --strip-components=1
( cd "$B/src" && patch -p1 -s < "$HERE/../leptos.patch" )
( cd "$B/src" && ac_cv_func_pselect=no ac_cv_func_confstr=no \
    ./configure --disable-nls --without-guile >/dev/null && make -j"$(nproc)" >/dev/null )
grep -q '^#define USE_POSIX_SPAWN 1' "$B/src/src/config.h" || {
    echo "run_host_tests.sh: make was not built with posix_spawn" >&2; exit 1; }
cd "$B/src/tests"
perl run_make_tests.pl -srcdir .. -make ../make
