#!/bin/sh
# run_host_tests.sh - SQLite built for this machine (Linux or WSL) with the
# pack's flags and leptos.c's stand-ins (fchmod and fchown failing as on
# LeptOS), then its shell tried: tables and a transaction, FTS5, JSON, the
# math functions, R*Tree, a lock between two processes (fcntl record locks,
# which LeptOS has), WAL with exclusive locking (README.md).
#
#   ./run_host_tests.sh          needs ../upstream (./build.sh first)
set -e

HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/../upstream
W=${WORK:-/tmp/leptos-sqlite-tests}
[ -f "$SRC/sqlite3.c" ] || { echo "run_host_tests.sh: run ../build.sh first" >&2; exit 1; }
rm -rf "$W"
mkdir -p "$W"
cd "$W"

# The pack's flags, from build.sh.
FLAGS=$(sed -n '/^FLAGS="/,/"$/p' "$HERE/../build.sh" | tr -d '\\\n' | sed 's/^FLAGS="//; s/"$//')
gcc $FLAGS -c "$SRC/sqlite3.c" -o sqlite3.o
gcc -O2 -c "$HERE/../leptos.c" -o leptos.o
gcc $FLAGS -c "$SRC/shell.c" -o shell.o
gcc -o sqlite3 shell.o sqlite3.o leptos.o -lm -lpthread -ldl
S=$W/sqlite3

fails=0
check() {   # check NAME EXPECTED SQL: PASS if the shell prints EXPECTED
    out=$("$S" -batch test.db "$3" 2>&1 || true)
    if [ "$out" = "$2" ]; then echo "PASS $1"; else echo "FAIL $1: got [$out], want [$2]"; fails=$((fails + 1)); fi
}

check "create, insert, select" "3" \
    "CREATE TABLE t(a INTEGER PRIMARY KEY, b TEXT); INSERT INTO t(b) VALUES ('x'),('y'),('z'); SELECT count(*) FROM t;"
check "transaction rolled back" "3" \
    "BEGIN; DELETE FROM t; ROLLBACK; SELECT count(*) FROM t;"
check "FTS5" "2" \
    "CREATE VIRTUAL TABLE d USING fts5(body); INSERT INTO d VALUES ('the quick fox'),('a lazy dog'),('quick and lazy'); SELECT count(*) FROM d WHERE d MATCH 'quick';"
check "JSON" "2" \
    "SELECT json_extract('{\"a\":[1,2,3]}', '\$.a[1]');"
check "math functions" "3.0" \
    "SELECT round(sqrt(9), 1);"
check "R*Tree" "1" \
    "CREATE VIRTUAL TABLE r USING rtree(id, x0, x1, y0, y1); INSERT INTO r VALUES (1, 0, 10, 0, 10); SELECT count(*) FROM r WHERE x0 < 5 AND x1 > 5;"
check "integrity_check" "ok" "PRAGMA integrity_check;"
check "journal file mode by umask (no fchmod)" "1" \
    "BEGIN; INSERT INTO t(b) VALUES ('w'); COMMIT; SELECT count(*) FROM t WHERE b = 'w';"

# A lock held by another process: the second one gets "database is locked".
(printf 'BEGIN EXCLUSIVE;\nSELECT 1;\n'; sleep 2; printf 'COMMIT;\n') | "$S" test.db >/dev/null &
holder=$!
sleep 0.5
out=$("$S" -batch test.db "INSERT INTO t(b) VALUES ('blocked');" 2>&1 || true)
wait "$holder"
case $out in
    *locked*) echo "PASS lock between processes"; ;;
    *) echo "FAIL lock between processes: got [$out]"; fails=$((fails + 1)) ;;
esac

check "WAL with exclusive locking" "$(printf 'exclusive\nwal\nwal|1')" \
    "PRAGMA locking_mode=EXCLUSIVE; PRAGMA journal_mode=WAL; CREATE TABLE w(x); INSERT INTO w VALUES (1); SELECT 'wal|' || count(*) FROM w;"
echo "$fails failed"
exit "$fails"
