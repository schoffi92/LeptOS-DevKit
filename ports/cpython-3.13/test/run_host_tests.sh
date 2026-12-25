#!/bin/sh
# run_host_tests.sh - checks python.lapp, and CPython built for this machine
# (Linux or WSL) the way build.sh builds it for LeptOS (README.md, "Tests"):
#
# - The pack's bin/python3 (LeptOS's): it starts through /lib/ld.so, needs
#   only LeptOS's libraries, finds every symbol it imports in them, exports
#   posix_stack_size, and has every module build.sh builds in. The pack holds
#   what its manifest lists.
# - The pack, run: the same source, patch, Setup.local and _leptos.c, with
#   config.site's answers about modules and d_type, built static for this
#   machine, put in place of bin/python3 in the unpacked pack, so that it
#   runs from the pack's own lib/python313.zip. Then test/checks.py, with
#   LeptOS's limit of 32 file descriptors, and the interactive interpreter
#   on a terminal.
#
#   ./run_host_tests.sh          needs ../python.lapp and ../upstream
#                                (../build.sh first)
#   ./run_host_tests.sh suite    and CPython's own tests of what LeptOS
#                                changes (os, time, sockets, processes,
#                                threads, archives, sqlite3, ...), some
#                                10000, but those that need what neither
#                                build has (_testcapi, resource, mmap),
#                                os.posix_spawn's scheduler= (ENOTSUP), and
#                                three that take socketpair's sockets for
#                                AF_UNIX when there is AF_UNIX (here, not
#                                on LeptOS)
#
# WORK (default: /tmp/leptos-cpython-tests) holds the build, some 400 MB.
# JOBS (default: every CPU) limits the compile jobs. Needs what build.sh
# needs, and python3 (any) for the terminal check.
set -e

HERE=$(cd "$(dirname "$0")" && pwd)
PORT=$(cd "$HERE/.." && pwd)
DK=$(cd "$PORT/../.." && pwd)
SRC=$PORT/upstream
LAPP=$PORT/python.lapp
W=${WORK:-/tmp/leptos-cpython-tests}
JOBS=${JOBS:-$(nproc)}
BZIP2=$(sed -n 's/^BZIP2=//p' "$PORT/build.sh")
XZ=$(sed -n 's/^XZ=//p' "$PORT/build.sh")
[ -f "$LAPP" ] && [ -f "$SRC/Modules/_leptos.c" ] || {
    echo "run_host_tests.sh: run ../build.sh first" >&2; exit 1; }
mkdir -p "$W"

fails=0
check() {   # check NAME COMMAND...: PASS if the command succeeds
    name=$1; shift
    if "$@" >"$W/out" 2>&1; then echo "PASS $name"; else echo "FAIL $name"; sed 's/^/    /' "$W/out"; fails=$((fails + 1)); fi
}

# ---- The pack, unpacked ---------------------------------------------------------
T=$W/t
rm -rf "$T"
mkdir -p "$T/apps/python" "$T/home"
python3 - "$LAPP" "$T/apps/python" <<'EOF'
import sys, zipfile
zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])
EOF
P=$T/apps/python
L=$W/leptos-python3
mv "$P/bin/python3" "$L"

# ---- LeptOS's bin/python3 -----------------------------------------------------------
check "starts through /lib/ld.so" sh -c "readelf -l '$L' | grep -q 'interpreter: /lib/ld.so'"
needed=$(readelf -d "$L" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | sort | tr '\n' ' ')
check "needs only libc, libz, libffi, libintl" test "$needed" = "libc.so.2 libffi.so.8 libintl.so.1 libz.so.1 "
nm -D --undefined-only "$L" | awk '{print $2}' | sed 's/@.*//' | sort -u > "$W/imports"
for n in $needed; do nm -D --defined-only "$DK/lib/${n%%.so*}.so" | awk '{print $3}'; done \
    | sed 's/@.*//' | sort -u > "$W/exports"
check "its $(wc -l < "$W/imports") imports are LeptOS's libraries' exports" \
    sh -c "comm -23 '$W/imports' '$W/exports' | sed 's/^/missing: /'; [ -z \"\$(comm -23 '$W/imports' '$W/exports')\" ]"
check "doesn't use socketpair (it fails on LeptOS)" sh -c "! grep -qx socketpair '$W/imports'"
check "exports posix_stack_size (libc reads it)" sh -c "nm -D --defined-only '$L' | grep -qw posix_stack_size"
# Every module build.sh builds is in (-export-dynamic shows their PyInit_).
for m in _bz2 _lzma _sqlite3 _curses _curses_panel _dbm _ctypes _decimal _socket \
         _multiprocessing _posixsubprocess zlib pyexpat termios fcntl select _leptos; do
    check "has module $m" sh -c "nm -D --defined-only '$L' | grep -qw PyInit_$m"
done
check "the zip holds compiled modules only" sh -c "python3 -c \"
import sys, zipfile
n = zipfile.ZipFile('$P/lib/python313.zip').namelist()
src = [x for x in n if x.endswith('.py')]
need = {'os.pyc', 'site.pyc', 'encodings/__init__.pyc', '_sysconfigdata__linux_.pyc', '_pyrepl/unix_console.pyc'}
sys.exit(bool(src) or not need <= set(n) or any(x.startswith('test/') for x in n))\""
check "the pack holds what its manifest lists" sh -c "python3 -c \"
import json, sys, zipfile
z = set(zipfile.ZipFile('$LAPP').namelist()) - {'manifest.json', 'SHA256SUMS', 'SHA256SUMS.minisig'}
m = {f['path'] for f in json.load(open('$P/manifest.json'))['files']}
sys.exit(z != m)\""

# ---- This machine's build ------------------------------------------------------------
# bzip2, xz and SQLite (ports/sqlite's flags) built static, as build.sh does.
D=$W/deps
if [ ! -f "$D/lib/liblzma.a" ]; then
    rm -rf "$D" && mkdir -p "$D/bzip2" "$D/xz" "$D/lib" "$D/include"
    curl -fsSL "https://sourceware.org/pub/bzip2/bzip2-$BZIP2.tar.gz" | tar -xz -C "$D/bzip2" --strip-components=1
    ( cd "$D/bzip2" && for f in blocksort huffman crctable randtable compress decompress bzlib; do
          gcc -O2 -fPIC -c $f.c -o $f.o || exit 1
      done && ar rcs "$D/lib/libbz2.a" *.o && cp bzlib.h "$D/include/" )
    curl -fsSL "https://github.com/tukaani-project/xz/releases/download/v$XZ/xz-$XZ.tar.gz" | tar -xz -C "$D/xz" --strip-components=1
    ( cd "$D/xz" && ./configure --prefix="$D" --disable-shared --disable-xz --disable-xzdec \
          --disable-lzmadec --disable-lzmainfo --disable-lzma-links --disable-scripts \
          --disable-doc --disable-nls >/dev/null && make -j"$JOBS" -C src/liblzma >/dev/null && \
      make -C src/liblzma install >/dev/null )
    SQ=$DK/ports/sqlite
    FLAGS=$(sed -n '/^FLAGS="/,/"$/p' "$SQ/build.sh" | tr -d '\\\n' | sed 's/^FLAGS="//; s/"$//')
    gcc $FLAGS -c "$SQ/upstream/sqlite3.c" -o "$D/sqlite3.o"
    gcc -O2 -c "$SQ/leptos.c" -o "$D/sqlite-leptos.o"
    ar rcs "$D/lib/libsqlite3.a" "$D/sqlite3.o" "$D/sqlite-leptos.o"
    cp "$SQ/upstream/sqlite3.h" "$D/include/"
fi
# config.site's answers that hold here too: every module static, the ones
# LeptOS can't have left out, no d_type, no socketpair; and its threads'
# stack size.
B=$W/build
mkdir -p "$B/Modules"
{ grep -E '^(MODULE_BUILDTYPE|py_cv_module_|ac_cv_dirent_d_type|ac_cv_func_socketpair)' "$PORT/config.site"
  echo 'CPPFLAGS="$CPPFLAGS -DTHREAD_STACK_SIZE=0x800000"'; } > "$W/host.site"
cd "$B"
if [ ! -f Makefile ] || [ "$PORT/config.site" -nt config.status ]; then
    CONFIG_SITE=$W/host.site "$SRC/configure" --prefix=/apps/python \
        --disable-ipv6 --without-mimalloc --without-ensurepip --disable-test-modules \
        --without-doc-strings \
        BZIP2_CFLAGS="-I$D/include" BZIP2_LIBS="-L$D/lib -lbz2" \
        LIBLZMA_CFLAGS="-I$D/include" LIBLZMA_LIBS="-L$D/lib -llzma" \
        LIBSQLITE3_CFLAGS="-I$D/include" LIBSQLITE3_LIBS="-L$D/lib -lsqlite3 -lm" >/dev/null
fi
cp "$PORT/Setup.local" Modules/Setup.local
make -j"$JOBS" python >/dev/null 2>"$W/make.err" || { cat "$W/make.err"; exit 1; }
cp python "$P/bin/python3"

# ---- The pack, run ---------------------------------------------------------------------
cd "$T"
mkdir -p "$T/home/.local/lib/python3.13/site-packages"
echo 'where = "user site"' > "$T/home/.local/lib/python3.13/site-packages/hello_leptos.py"
run() {     # run COMMAND...: in the pack's world, with 32 descriptors at most
    ( ulimit -n 32; env -i HOME="$T/home" PATH=/usr/bin:/bin TERM=dumb EXPECT_PREFIX="$P" "$@" )
}
check "starts, saying nothing" sh -c "[ -z \"\$( (ulimit -n 32; env -i HOME='$T/home' '$P/bin/python3' -c pass) 2>&1)\" ]"
run "$P/bin/python3" "$HERE/checks.py" || fails=$((fails + $?))

# The interactive interpreter on a terminal: the new REPL (_pyrepl, from
# the zip; LeptOS's _curses, here ctypes' ncurses), a sum, history saved.
check "the REPL on a terminal, with history" python3 - "$P/bin/python3" "$T/home" <<'EOF'
import os, pty, select, sys, time
exe, home = sys.argv[1], sys.argv[2]
pid, fd = pty.fork()
if pid == 0:
    os.execve(exe, [exe], {"HOME": home, "TERM": "xterm", "PATH": "/usr/bin:/bin"})
out = b""
def read_until(token, secs=20):
    global out
    end = time.time() + secs
    while token not in out and time.time() < end:
        if select.select([fd], [], [], 0.2)[0]:
            try:
                out += os.read(fd, 4096)
            except OSError:
                break
    return token in out
ok = read_until(b">>> ")
os.write(fd, b"6 * 7\r")
ok = ok and read_until(b"42")
ok = ok and b"\x1b[?2004h" in out          # bracketed paste: _pyrepl, not the basic REPL
os.write(fd, b"exit()\r")
os.waitpid(pid, 0)
ok = ok and os.path.exists(os.path.join(home, ".python_history"))
if not ok:
    print(out.decode(errors="replace")[-600:])
sys.exit(not ok)
EOF

# ---- CPython's own tests --------------------------------------------------------------
if [ "$1" = suite ]; then
    # Left out: what neither build has (_testcapi, resource, mmap);
    # scheduler= (ENOTSUP by design); tests that expect socketpair's sockets
    # to be AF_UNIX (or to pass descriptors) where AF_UNIX exists: here it
    # does, and socketpair is socket.py's TCP pair; on LeptOS there is no
    # AF_UNIX, and they are skipped.
    cd "$B"
    make -s pybuilddir.txt >/dev/null 2>&1
    check "CPython's tests" ./python -m test -j"$JOBS" \
        test_os test_posix test_time test_socket test_select test_signal \
        test_subprocess test_threading test_asyncio test_tempfile test_shutil \
        test_glob test_pathlib test_tarfile test_zipfile test_zipimport test_zlib \
        test_bz2 test_lzma test_sqlite3 test_dbm test_json test_decimal \
        test_ctypes test_site test_getpath \
        -i 'test_setscheduler_*' -i test_pipe2_c_limits \
        -i test_close_fds_when_max_fd_is_lowered -i test_finalize_daemon_thread_hang \
        -i '*BasicSocketPairTest.testDefaults' -i '*testSendAndRecvFds' \
        -i test_sendmsg_reentrant_ancillary_mutation
    tail -4 "$W/out"
fi

echo "$fails failed"
exit "$fails"
