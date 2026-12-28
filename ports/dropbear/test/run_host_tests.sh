#!/bin/sh
# run_host_tests.sh - Dropbear as the pack has it (leptos.patch, with
# DROPBEAR_LEPTOS on: sessions relayed over pipes, ptys without names,
# /etc/dropbear made), built for this machine (Linux or WSL) and tried on
# 127.0.0.1 (22 checks): the server runs as you, on a port of its own, with its keys
# and host keys in WORK (~/.cache/leptos-dropbear-tests), so nothing of
# yours (~/.ssh) is read or written. Not in /tmp: Dropbear refuses an
# authorized_keys below a folder others may write to.
#
# On LeptOS a forked child gets no sockets. Here it gets them, so the relay
# closes them in the child, and a test checks that a session has none:
# what works here works without them.
#
#   ./run_host_tests.sh      needs ../build.sh run first (the patched source)
set -e

HERE=$(cd "$(dirname "$0")" && pwd)
PORT_DIR=$(cd "$HERE/.." && pwd)
SRC=$PORT_DIR/upstream
W=${WORK:-$HOME/.cache/leptos-dropbear-tests}
JOBS=${JOBS:-6}
SSH_PORT=${SSH_PORT:-22722}
[ -d "$SRC/.git" ] || { echo "run_host_tests.sh: run ../build.sh first" >&2; exit 1; }

rm -rf "$W"
mkdir -p "$W/b" "$W/keys" "$W/home" "$W/www" "$W/etc"   # etc/, as LeptOS has /etc: not etc/dropbear
chmod 700 "$W/keys"
B=$W/b

# ---- Build: the pack's options, with this machine's paths -----------------
sed -e "s|/apps/dropbear/bin|$B|g" "$PORT_DIR/localoptions.h" > "$B/localoptions.h"
cat >> "$B/localoptions.h" <<EOF

/* run_host_tests.sh: host keys in WORK, in a folder that is not there yet */
#define ED25519_PRIV_FILENAME "$W/etc/dropbear/dropbear_ed25519_host_key"
#define ECDSA_PRIV_FILENAME "$W/etc/dropbear/dropbear_ecdsa_host_key"
#define RSA_PRIV_FILENAME "$W/etc/dropbear/dropbear_rsa_host_key"
#define DSS_PRIV_FILENAME "$W/etc/dropbear/dropbear_dss_host_key"
EOF
cd "$B"
gcc -O2 -Wall -c "$PORT_DIR/leptos.c" -o leptos.o
"$SRC/configure" LIBS="$B/leptos.o" --enable-bundled-libtom --disable-zlib \
    --disable-pam --disable-syslog --disable-shadow --disable-lastlog \
    --disable-utmp --disable-utmpx --disable-wtmp --disable-wtmpx \
    --disable-loginfunc --disable-pututline --disable-pututxline > configure.log
make -j"$JOBS" PROGRAMS="dropbear dbclient dropbearkey scp" > make.log

fails=0
pass() { echo "PASS $1"; }
fail() { echo "FAIL $1: $2"; fails=$((fails + 1)); }
same() { if [ "$2" = "$3" ]; then pass "$1"; else fail "$1" "got [$2], want [$3]"; fi; }

# ---- Keys and the server ---------------------------------------------------
"$B/dropbearkey" -t ed25519 -f "$W/id" > /dev/null 2>&1
"$B/dropbearkey" -y -f "$W/id" 2>/dev/null | grep '^ssh-' > "$W/keys/authorized_keys"
chmod 600 "$W/keys/authorized_keys"

"$B/dropbear" -F -R -p "127.0.0.1:$SSH_PORT" -D "$W/keys" -P "$W/dropbear.pid" \
    2> "$W/server.log" &
SERVER=$!
trap 'kill $SERVER 2>/dev/null; [ -n "$WWW" ] && kill $WWW 2>/dev/null; true' EXIT
for _ in 1 2 3 4 5 6 7 8 9 10; do
    sleep 0.3
    grep -q "Not backgrounding" "$W/server.log" 2>/dev/null && break
done

ME=$(id -un)
export HOME="$W/home"           # dbclient's known_hosts: not yours
ssh() { "$B/dbclient" -yy -i "$W/id" -p "$SSH_PORT" "$ME@127.0.0.1" "$@"; }

# ---- Tests -----------------------------------------------------------------
set +e                          # a failing check is counted, not the end
same "a command" "$(ssh echo hello 2>/dev/null)" "hello"
same "host key made, in a folder made for it" \
    "$(stat -c %a "$W/etc/dropbear" 2>&1) $(test -s "$W/etc/dropbear/dropbear_ed25519_host_key" && echo key)" \
    "700 key"

ssh 'exit 3' 2>/dev/null
same "exit status" "$?" "3"

same "stdin and stdout" "$(printf abc | ssh 'tr a-z A-Z' 2>/dev/null)" "ABC"

# The session's own process: the shell's parent. Its descriptors must hold
# no socket (as a forked child on LeptOS has none), only pipes.
fds=$(ssh 'ls -l /proc/$PPID/fd 2>&1' 2>/dev/null)
case $fds in
    *socket:*) fail "the session has no socket" "$fds" ;;
    *pipe:*)   pass "the session has no socket (pipes only)" ;;
    *)         fail "the session has no socket" "no pipes either: $fds" ;;
esac

client=$(ssh 'echo $SSH_CLIENT' 2>/dev/null)
case $client in
    "127.0.0.1 "*" $SSH_PORT") pass "SSH_CLIENT (the relayed connection's addresses)" ;;
    *) fail "SSH_CLIENT" "[$client]" ;;
esac
grep -q "Child connection from 127.0.0.1:" "$W/server.log" \
    && pass "the server logs the client's address" \
    || fail "the server logs the client's address" "$(tail -3 "$W/server.log")"

head -c 8388608 /dev/urandom > "$W/big"
ssh "cat > $W/up.bin" < "$W/big" 2>/dev/null
cmp -s "$W/big" "$W/up.bin" && pass "8 MiB up" || fail "8 MiB up" "differs"
ssh "cat $W/big" > "$W/down.bin" 2>/dev/null
cmp -s "$W/big" "$W/down.bin" && pass "8 MiB down" || fail "8 MiB down" "differs"

start=$(date +%s)
# (5: Dropbear lets 5 connections from one address wait for their login)
pids=
for i in 1 2 3 4 5; do
    ssh "sleep 2; echo ok$i" > "$W/par$i" 2>/dev/null &
    pids="$pids $!"
done
for p in $pids; do wait "$p" 2>/dev/null || true; done
took=$(( $(date +%s) - start ))
got=$(cat "$W"/par1 "$W"/par2 "$W"/par3 "$W"/par4 "$W"/par5 | tr '\n' ' ')
same "5 sessions at once" "$got" "ok1 ok2 ok3 ok4 ok5 "
[ "$took" -lt 6 ] && pass "5 sessions at once, side by side (${took}s)" \
    || fail "5 sessions at once, side by side" "${took}s"

# A pty (dbclient -t wants a terminal of its own: pty_run.py gives it one
# of 30x100, which must reach the session's pty).
ptyout=$(python3 "$HERE/pty_run.py" 30 100 "$B/dbclient" -yy -t -i "$W/id" -p "$SSH_PORT" \
    "$ME@127.0.0.1" 'test -t 0 && test -t 1 && echo TTY; ps -o tty= -p $$; stty size' 2>&1 < /dev/null)
case $ptyout in *TTY*) pass "a pty" ;; *) fail "a pty" "[$ptyout]" ;; esac
case $ptyout in
    *pts/*) pass "the pty is the shell's controlling terminal" ;;
    *)      fail "the pty is the shell's controlling terminal" "[$ptyout]" ;;
esac
case $ptyout in *"30 100"*) pass "the window's size" ;; *) fail "the window's size" "[$ptyout]" ;; esac

# scp: the client runs dbclient; the server runs scp -t from its PATH.
# (scp's dbclient has no -yy: the host key goes in known_hosts first)
"$B/dbclient" -y -i "$W/id" -p "$SSH_PORT" "$ME@127.0.0.1" true > /dev/null 2>&1 < /dev/null || true
printf 'over scp\n' > "$W/scp-src.txt"
"$B/scp" -i "$W/id" -P "$SSH_PORT" "$W/scp-src.txt" "$ME@127.0.0.1:$W/scp-up.txt" > /dev/null 2>&1 || true
same "scp up" "$(cat "$W/scp-up.txt" 2>&1)" "over scp"
"$B/scp" -i "$W/id" -P "$SSH_PORT" "$ME@127.0.0.1:$W/big" "$W/scp-down.bin" > /dev/null 2>&1 || true
cmp -s "$W/big" "$W/scp-down.bin" && pass "scp down (8 MiB)" || fail "scp down (8 MiB)" "differs"

# A forwarded port: the session opens the connection itself.
printf 'forwarded\n' > "$W/www/f.txt"
HTTP_PORT=$((SSH_PORT + 1)); LOCAL_PORT=$((SSH_PORT + 2))
(cd "$W/www" && exec python3 -m http.server --bind 127.0.0.1 "$HTTP_PORT") > /dev/null 2>&1 &
WWW=$!
"$B/dbclient" -yy -i "$W/id" -p "$SSH_PORT" -N -L "$LOCAL_PORT:127.0.0.1:$HTTP_PORT" \
    "$ME@127.0.0.1" > /dev/null 2>&1 &
FWD=$!
sleep 1.5
same "a forwarded port (-L)" "$(curl -s "http://127.0.0.1:$LOCAL_PORT/f.txt" 2>&1)" "forwarded"
kill $FWD 2>/dev/null || true
# ... and the other way: the session listens, the client connects.
REMOTE_PORT=$((SSH_PORT + 3))
"$B/dbclient" -yy -i "$W/id" -p "$SSH_PORT" -N -R "$REMOTE_PORT:127.0.0.1:$HTTP_PORT" \
    "$ME@127.0.0.1" > /dev/null 2>&1 &
FWD=$!
sleep 1.5
same "a forwarded port (-R)" "$(curl -s "http://127.0.0.1:$REMOTE_PORT/f.txt" 2>&1)" "forwarded"
kill $FWD 2>/dev/null || true

# A client that goes away in the middle (killed): its session ends, the
# server stays and serves on.
"$B/dbclient" -yy -i "$W/id" -p "$SSH_PORT" "$ME@127.0.0.1" "cat $W/big; sleep 30" \
    > /dev/null 2>&1 &
GONE=$!                         # dbclient itself (ssh is a shell function)
sleep 1
kill -9 $GONE 2>/dev/null
wait $GONE 2>/dev/null
left=
for _ in 1 2 3 4 5 6 7 8 9 10; do
    sleep 0.5
    left=$(pgrep -P "$SERVER")
    [ -z "$left" ] && break
done
[ -z "$left" ] && pass "a client gone in the middle: its session ends" \
    || fail "a client gone in the middle: its session ends" "still there: $left"
kill -0 "$SERVER" 2>/dev/null && pass "and the server stays" \
    || fail "and the server stays" "it ended"
same "and serves the next" "$(ssh echo again 2>/dev/null)" "again"

# A key it doesn't know is refused.
"$B/dropbearkey" -t ed25519 -f "$W/other" > /dev/null 2>&1
out=$("$B/dbclient" -yy -i "$W/other" -p "$SSH_PORT" "$ME@127.0.0.1" echo in < /dev/null 2>&1)
code=$?
[ "$code" -ne 0 ] && [ "$out" != "in" ] && pass "an unknown key is refused" \
    || fail "an unknown key is refused" "[$out] $code"

echo "run_host_tests.sh: $fails failed"
exit "$fails"
