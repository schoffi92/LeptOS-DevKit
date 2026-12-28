#!/bin/bash
# run_host_tests.sh - rsync as the pack has it (leptos.patch and leptos.c,
# RSYNC_LEPTOS on), built for this machine (Linux or WSL), with leptosish.c
# making the system behave as LeptOS and RatFS do. Its partners are this
# machine's own rsync, as a server on 127.0.0.1 and over SSH, with the
# Dropbear of ports/dropbear's tests (without that, the SSH tests are left
# out). Files in WORK (~/.cache/leptos-rsync-tests).
set -u

HERE=$(cd "$(dirname "$0")" && pwd)
PORT=$(cd "$HERE/.." && pwd)
W=${WORK:-$HOME/.cache/leptos-rsync-tests}
DROPBEAR=${DROPBEAR:-$HOME/.cache/leptos-dropbear-tests/b}
JOBS=${JOBS:-6}
P=${RSYNC_PORT:-22873}
command -v rsync > /dev/null || { echo "run_host_tests.sh: needs this machine's own rsync" >&2; exit 1; }

# ---- Build -------------------------------------------------------------
if [ -z "${KEEP:-}" ] || [ ! -x "$W/b/rsync" ]; then
    rm -rf "$W"
    mkdir -p "$W/b"
    "$PORT/build.sh" source "$W/src" || exit 1
    cp "$PORT/leptos.c" "$HERE/leptosish.c" "$W/"
    cd "$W/b" || exit 1
    gcc -O2 -Wall -Wextra -c ../leptos.c -o leptos.o || exit 1
    ../src/configure CPPFLAGS="-DRSYNC_LEPTOS" LIBS="$W/b/leptos.o" --with-rsh="$DROPBEAR/dbclient" \
        --with-included-popt --with-included-zlib --disable-openssl --disable-openat2 \
        --disable-xxhash --disable-zstd --disable-lz4 --disable-idn --disable-ipv6 \
        --disable-acl-support --disable-xattr-support --disable-roll-simd \
        --disable-md5-asm --disable-md2man --disable-debug \
        ac_cv_func_utimensat=no ac_cv_func_fchmod=no ac_cv_func_chroot=no ac_cv_func_lutimes=no \
        rsync_cv_HAVE_SOCKETPAIR=no rsync_cv_HAVE_SECURE_MKSTEMP=no ac_cv_func_mknod=no \
        ac_cv_func_linkat=no ac_cv_func_mknodat=no ac_cv_func_mkfifoat=no ac_cv_func_lchmod=no rsync_cv_HAVE_DIRFD=no ac_cv_func_fdopendir=no ac_cv_func_fallocate=no > configure.log 2>&1 || { tail -5 configure.log; exit 1; }
    make -j"$JOBS" rsync > make.log 2>&1 || { grep error make.log; exit 1; }
    gcc -O2 -Wall -Wno-unused-parameter -shared -fPIC -o leptosish.so ../leptosish.c -ldl || exit 1
fi
cp "$W/b/rsync" "$W/b/rsync-leptos"
T=$W/t
rm -rf "$T"
mkdir -p "$T/rat" "$T/ext" "$T/mod"
cd "$T" || exit 1
R=$T/lrsync
cat > "$R" <<EOF
#!/bin/sh
RATFS=$T/rat LD_PRELOAD=$W/b/leptosish.so exec $W/b/rsync-leptos "\$@"
EOF
chmod +x "$R"

fails=0 n=0
pass() { n=$((n + 1)); echo "PASS $1"; }
fail() { fails=$((fails + 1)); echo "FAIL $1${2:+: $2}"; }
is() { if [ "$2" = "$3" ]; then pass "$1"; else fail "$1" "got [$2], want [$3]"; fi; }
ok() { local what=$1; shift; if "$@" > out 2>&1; then pass "$what"; else fail "$what" "$(tail -3 out)"; fi; }
same() { if diff -r --no-dereference "$2" "$3" > out 2>&1; then pass "$1"; else fail "$1" "$(head -3 out)"; fi; }

# ---- A tree -------------------------------------------------------------
tree() {
    mkdir -p "$1/sub/deep" "$1/empty"
    echo hello > "$1/a.txt"
    head -c 3000000 /dev/urandom > "$1/sub/big"
    head -c 100000 /dev/zero > "$1/sub/zeros"
    echo x > "$1/sub/deep/with space"
    echo ü > "$1/sub/deep/árvíztűrő"
    : > "$1/none"
    ln -s a.txt "$1/link"
    ln -s ../nowhere "$1/sub/dangling"
    chmod 640 "$1/a.txt"
    chmod 755 "$1/sub/zeros"
    for i in $(seq 300); do echo "$i" > "$1/sub/deep/f$i"; done
    touch -d '2020-02-02 02:02:02' "$1/a.txt" "$1/sub/big"
}
tree ext/src

# ---- Here ---------------------------------------------------------------
ok "local copy, ext2 to ext2" "$R" -a ext/src/ ext/dst/
same "the same tree" ext/src ext/dst
is "times and modes are kept" "$(stat -c '%Y %a' ext/dst/a.txt)" "$(stat -c '%Y %a' ext/src/a.txt)"
is "again: nothing to do" "$("$R" -ai ext/src/ ext/dst/)" ""
ok "ext2 to RatFS" "$R" -a ext/src/ rat/dst/
same "the same tree on RatFS" ext/src rat/dst
rm ext/dst/a.txt; echo more > ext/dst/extra
"$R" -a --delete ext/src/ ext/dst/; same "--delete" ext/src ext/dst
(cd ext && "$R" -a src/ reldst/); same "a relative destination" ext/src ext/reldst

# RatFS keeps no times: a change that keeps the size must not be missed.
cp -r --no-dereference ext/src rat/src
ok "RatFS to ext2" "$R" -a rat/src/ ext/fromrat/
sleep 1.1                               # times are whole seconds
echo HELLO > rat/src/a.txt
"$R" -a rat/src/ ext/fromrat/
is "a change of the same size on RatFS is copied" "$(cat ext/fromrat/a.txt)" HELLO
rsync -a rat/src/ ext/o/ && echo WORLD > ext/o/a.txt && "$R" -a ext/o/ rat/dst/
is "... and one on ext2 to RatFS" "$(cat rat/dst/a.txt)" WORLD
is "the date is the day of the copy, not 1970" "$(( $(date +%s) - $(stat -c %Y ext/fromrat/a.txt) < 100 ))" 1
is "-c: only what differs" "$("$R" -rlc --out-format=%n rat/src/ ext/fromrat/)" ""

cp -r rat/src rat/mv
"$R" -a --remove-source-files rat/mv/ ext/moved/ > out 2>&1
is "--remove-source-files from RatFS" "$(find rat/mv -type f | wc -l) $(cat out)" "0 "

mkdir ext/h; echo one > ext/h/1; ln ext/h/1 ext/h/2; echo other > ext/h/3
"$R" -aH ext/h/ ext/h2/
is "-H: hard links on ext2" "$(stat -c %h ext/h2/1 ext/h2/2 ext/h2/3 | tr '\n' ' ')" "2 2 1 "
"$R" -aH ext/h/ rat/h2/ > out 2>&1; code=$?
is "-H to RatFS: copies" "$code $(cat out rat/h2/1 rat/h2/2 rat/h2/3 | tr '\n' ' ')" "0 one one other "

long=$(printf 'n%.0s' $(seq 123))
mkdir ext/l; echo long > "ext/l/$long"
ok "a name of 123 bytes on RatFS" "$R" -a ext/l/ rat/l/
echo short > ext/in; mkdir -p rat/in; echo "much longer than that" > rat/in/in
"$R" --inplace ext/in rat/in/ > out 2>&1
is "--inplace, shorter, on RatFS: an error" "$? $(grep -c 'ftruncate failed' out)" "23 1"
"$R" ext/in rat/in/; is "... and right without it" "$(cat rat/in/in)" short
ok "--sparse" "$R" -aS ext/src/ rat/sparse/; same "... the same tree" ext/src rat/sparse
ok "--backup" "$R" -a --backup --backup-dir="$T/rat/bak" rat/src/ rat/dst/
is "... the old file is there" "$(cat rat/bak/a.txt)" WORLD
ok "--link-dest" "$R" -a --link-dest="$T/ext/src" ext/src/ ext/ld/
is "... linked" "$(stat -c %h ext/ld/a.txt)" 2
printf 'a.txt\nsub/zeros\n' > list
"$R" -a --files-from=list ext/src/ ext/ff/; is "--files-from" "$(cd ext/ff && find . -type f | sort | tr '\n' ' ')" "./a.txt ./sub/zeros "
"$R" -a --exclude=deep --exclude='*.txt' ext/src/ ext/ex/; is "--exclude" "$(cd ext/ex && find . -type f | sort | tr '\n' ' ')" "./none ./sub/big ./sub/zeros "
"$R" -aL --exclude=dangling ext/src/ ext/L/; is "-L follows links" "$([ -L ext/L/link ] || cat ext/L/link)" hello
"$R" --daemon --no-detach > out 2>&1; is "--daemon is refused" "$? $(grep -c 'does not run on LeptOS' out)" "4 1"
"$R" --server --daemon . < /dev/null > out 2>&1; is "... over SSH as well" "$?" 4

# ---- rsync:// -----------------------------------------------------------
cat > conf <<EOF
port = $P
address = 127.0.0.1
use chroot = no
munge symlinks = no
pid file = $T/pid
log file = $T/log
[mod]
path = $T/mod
read only = no
[secret]
path = $T/ext/src
auth users = jack
secrets file = $T/secrets
EOF
echo jack:pw > secrets; echo pw > pw; echo no > badpw; chmod 600 secrets pw badpw
rsync --daemon --config=conf
U=rsync://127.0.0.1:$P
for i in 1 2 3 4 5 6 7 8 9 10; do [ -f pid ] && break; sleep 0.2; done
ok "push to an rsync server" "$R" -a ext/src/ $U/mod/up/; same "... the same tree" ext/src mod/up
ok "pull from one" "$R" -a $U/mod/up/ rat/down/; same "... the same tree" ext/src rat/down
ok "pull, compressed" "$R" -az $U/mod/up/ ext/downz/; same "... the same tree" ext/src ext/downz
is "again: nothing to do" "$("$R" -ai $U/mod/up/ ext/downz/)" ""
"$R" $U/ > out 2>&1; is "the list of modules" "$(cut -f1 out | tr -d ' ' | tr '\n' ' ')" "mod secret "
"$R" -a $U/mod/nothere ext/zz > out 2>&1; is "a pull that fails: its exit status" "$?" 23
"$R" -a $U/nomodule/ ext/zz > out 2>&1; is "no such module" "$?" 5
ok "a password" "$R" -a --password-file=pw rsync://jack@127.0.0.1:$P/secret/ ext/sec/
"$R" -a --password-file=badpw rsync://jack@127.0.0.1:$P/secret/ ext/sec2/ > out 2>&1; is "a wrong one" "$?" 5
head -c 40000000 /dev/urandom > mod/huge
ok "40 MB through the relay" "$R" $U/mod/huge rat/huge; ok "... unharmed" cmp mod/huge rat/huge
"$R" --bwlimit=2000 $U/mod/huge ext/part/ > out 2>&1 & pid=$!
sleep 1.5; kill -TERM $pid; wait $pid; code=$?
sleep 0.3
is "stopped half way: ends, and leaves nothing" "$code $(ls -A ext/part 2>/dev/null | wc -l) $(pgrep -fc "$W/b/rsync-leptos")" "20 0 0"
kill "$(cat pid)"

# ---- SSH ----------------------------------------------------------------
if [ -x "$DROPBEAR/dropbear" ] && [ -x "$DROPBEAR/dbclient" ]; then
    SP=$((P + 1)); K=$W/keys; rm -rf "$K"; mkdir -m 700 "$K"
    "$DROPBEAR/dropbearkey" -t ed25519 -f "$K/id" 2>/dev/null | grep ^ssh- > "$K/authorized_keys"
    "$DROPBEAR/dropbearkey" -t ed25519 -f "$K/host" > /dev/null 2>&1
    chmod 600 "$K"/*
    "$DROPBEAR/dropbear" -F -r "$K/host" -D "$K" -p 127.0.0.1:$SP > sshlog 2>&1 & sshd=$!
    sleep 0.5
    export RSYNC_RSH="$DROPBEAR/dbclient -y -y -i $K/id -p $SP"
    H=$(id -un)@127.0.0.1
    ok "push over SSH" "$R" -a ext/src/ "$H:$T/ext/ssh1/"; same "... the same tree" ext/src ext/ssh1
    ok "pull over SSH" "$R" -a "$H:$T/ext/src/" rat/ssh2/; same "... the same tree" ext/src rat/ssh2
    ok "the port at the other end: push to it" rsync -a -e "$RSYNC_RSH" --rsync-path="$R" ext/src/ "$H:$T/rat/ssh3/"; same "... the same tree" ext/src rat/ssh3
    ok "... pull from it" rsync -a -e "$RSYNC_RSH" --rsync-path="$R" "$H:$T/rat/src/" ext/ssh4/; same "... the same tree" rat/src ext/ssh4
    sleep 1.1
    echo BYEBY > rat/src/a.txt
    rsync -a -e "$RSYNC_RSH" --rsync-path="$R" "$H:$T/rat/src/" ext/ssh4/
    is "... a change of the same size on RatFS" "$(cat ext/ssh4/a.txt)" BYEBY
    kill $sshd
else
    echo "SKIP over SSH: run ports/dropbear/test/run_host_tests.sh first"
fi

echo "$n passed, $fails failed"
[ $fails -eq 0 ]
