#!/bin/sh
# run_host_tests.sh - what the simulator cannot do: the C modules' tests, on
# Linux or WSL. It fetches Lua 5.5 and builds it here (build/), compiles
# csrc/ for this machine, and runs tests/*.lua with them.
#
# Also checked: that the modules built for LeptOS ask only for functions
# that LeptOS's libraries have.
set -e
HERE=$(cd "$(dirname "$0")/.." && pwd)
DK=$(cd "$HERE/../.." && pwd)
WORK=${WORK:-$HERE/build/host}
LUA_VERSION=5.5.0
SQL=$DK/ports/sqlite
mkdir -p "$WORK/lib"
if [ ! -x "$WORK/lua" ]; then
    curl -fsSL "https://www.lua.org/ftp/lua-$LUA_VERSION.tar.gz" | tar -xz -C "$WORK"
    make -s -C "$WORK/lua-$LUA_VERSION/src" linux >/dev/null
    cp "$WORK/lua-$LUA_VERSION/src/lua" "$WORK/lua"
fi
INC="-I$WORK/lua-$LUA_VERSION/src"
CF="-O2 -g -Wall -Wextra -fPIC -shared"
# $1 is missing, or older than one of the others
old() { t=$1; shift; for f; do [ "$t" -nt "$f" ] || return 0; done; return 1; }
if old "$WORK/lib/chesscore.so" "$HERE/csrc/chesscore.c" "$HERE/csrc/rules.h"; then
    gcc $CF $INC -o "$WORK/lib/chesscore.so" "$HERE/csrc/chesscore.c" -lpthread
fi
if [ -f "$SQL/lsqlite.c" ] && [ -f "$SQL/upstream/sqlite3.c" ]; then
    [ -f "$WORK/sqlite3.o" ] || gcc -O2 -fPIC -DSQLITE_THREADSAFE=1 -c -o "$WORK/sqlite3.o" "$SQL/upstream/sqlite3.c"
    if old "$WORK/lib/lsqlite.so" "$SQL/lsqlite.c"; then
        gcc $CF $INC -I"$SQL/upstream" -o "$WORK/lib/lsqlite.so" "$SQL/lsqlite.c" "$WORK/sqlite3.o" -lm -lpthread
    fi
fi
cd "$HERE"
fail=0
pids=
for t in ${*:-tests/*_test.lua tests/host/*_check.lua}; do
    n=$(basename "$t" .lua)
    LUA_CPATH="$WORK/lib/?.so" LUA_PATH="src/?.lua;tests/host/?.lua" timeout 300 "$WORK/lua" tests/host/run.lua "$t" >"$WORK/$n.log" 2>&1 &
    pids="$pids $!:$n"
done
for p in $pids; do
    if wait "${p%%:*}"; then grep -c PASS "$WORK/${p##*:}.log" | sed "s/^/${p##*:}: all passed: /"
    else fail=1; cat "$WORK/${p##*:}.log"; fi
done
exit $fail
