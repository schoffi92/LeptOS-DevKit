#!/bin/sh
# run.sh - the tests with the very modules LeptOS gets, chesscore.so and
# lsqlite.so, and LeptOS's own C library and Lua, on Linux or WSL: through
# ports/vnc/test/leptrun.c, inside the simulator. LeptOS's kernel is not
# part of it. First: make lapp, and ports/sqlite/build.sh.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
APP=$(cd "$HERE/../.." && pwd)
DK=$(cd "$APP/../.." && pwd)
WORK=${WORK:-$APP/build/leptos}
LSQL=$DK/ports/sqlite/build/lsqlite.so
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
mkdir -p "$WORK/inc"
ln -sfn "$DK/include/rat" "$WORK/inc/rat"
gcc -O2 -Wno-unused-parameter -fno-stack-protector -static-pie -I"$WORK/inc" -o "$WORK/leptrun" "$DK/ports/vnc/test/leptrun.c"
cp "$APP/lib/lua/chesscore.so" "$LSQL" "$WORK/"
(cd "$WORK" && "$DK/bin/leptos-cc" -rdynamic -o luahost "$HERE/luahost.c" ./chesscore.so ./lsqlite.so)
rm -rf "$WORK/lib"
mkdir "$WORK/lib"
cp -L "$DK"/lib/libc.so* "$DK"/lib/liblua.so* "$WORK/chesscore.so" "$WORK/lsqlite.so" "$WORK/lib/"
pids=
for t in ${*:-engine store freegame trainer lsqlite}; do
    f=tests/${t}_test.lua; [ -f "$APP/$f" ] || f=tests/host/${t}_check.lua
    (
        export LEPTOS_SIM_STATE="$WORK/sim-$t"
        "$DK/bin/leptos-sim" --fresh -- true >/dev/null 2>&1
        r=$LEPTOS_SIM_STATE/root
        cp "$WORK/leptrun" "$r/bin/leptrun"
        mkdir -p "$r/tmp/chess/assets"
        cp -r "$APP/src" "$APP/tests" "$r/tmp/chess/"
        cp "$APP/assets/endings.bin" "$r/tmp/chess/assets/"
        timeout 55 "$DK/bin/leptos-sim" -- sh -c "cd /tmp/chess && leptrun '$WORK/lib' '$WORK/luahost' tests/host/run.lua $f; echo EXIT \$?"
    ) >"$WORK/$t.log" 2>&1 &
    pids="$pids $!:$t"
done
fail=0
for p in $pids; do
    t=${p##*:}
    wait "${p%%:*}" || true
    if grep -q '^EXIT 0' "$WORK/$t.log" && ! grep -q '^FAIL' "$WORK/$t.log"; then echo "$t: $(grep -c '^PASS' "$WORK/$t.log") passed"
    else fail=1; echo "$t: FAILED"; tail -12 "$WORK/$t.log"; fi
done
exit $fail
