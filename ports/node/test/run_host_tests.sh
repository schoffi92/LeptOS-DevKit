#!/bin/sh
# run_host_tests.sh - checks node.lapp, and Node built for this machine
# (Linux or WSL) with LeptOS's code paths (README.md, "Tests"):
#
# - The pack's bin/node (LeptOS's): it starts through /lib/ld.so, needs only
#   LeptOS's libraries, finds every symbol it imports in them, and exports
#   posix_stack_size. The pack holds what its manifest lists.
# - Node for this machine: the same source and patches, the same configure
#   options, with __LeptOS__ defined (V8's, OpenSSL's, c-ares' and Node's
#   LeptOS paths), on libuv with its LeptOS paths (poll, posix_spawn,
#   one-way pipes; ports/libuv/test/host_syscalls.c in place of LeptOS's
#   system calls). Then test/checks.js with LeptOS's limit of 32 file
#   descriptors, and the REPL on a terminal.
#
#   ./run_host_tests.sh          needs ../node.lapp and ../build.sh's WORK
#   ./run_host_tests.sh suite    and Node's own tests (test/parallel and
#                                test/sequential), but those of what neither
#                                build has (WebAssembly, Intl, the inspector)
#                                or LeptOS has not (IPC, Unix sockets, IPv6,
#                                fs.watch): suite.skip says which, and why
#
# WORK: build.sh's (default ../work), whose node-v16.20.2 it copies. TWORK
# (default /tmp/leptos-node-tests) holds this machine's build, some 4 GB.
# JOBS (default: every CPU) limits the compile jobs.
set -e
SUITE=$1       # "set --" below takes the place of $1

HERE=$(cd "$(dirname "$0")" && pwd)
PORT=$(cd "$HERE/.." && pwd)
DK=$(cd "$PORT/../.." && pwd)
WORK=${WORK:-$PORT/work}
SRC=$WORK/node-$(sed -n 's/^NODE_VERSION=\([^ ]*\).*/\1/p' "$PORT/build.sh")
LAPP=$PORT/node.lapp
W=${TWORK:-/tmp/leptos-node-tests}
JOBS=${JOBS:-$(nproc)}
[ -f "$LAPP" ] && [ -f "$SRC/.leptos-configured" ] || {
    echo "run_host_tests.sh: run ../build.sh first (with the same WORK)" >&2; exit 1; }
[ -f "$DK/ports/libuv/upstream/src/unix/leptos.c" ] || {
    echo "run_host_tests.sh: run ports/libuv/build.sh first" >&2; exit 1; }
mkdir -p "$W"

fails=0
check() {   # check NAME COMMAND...: PASS if the command succeeds
    name=$1; shift
    if "$@" >"$W/out" 2>&1; then echo "PASS $name"; else echo "FAIL $name"; sed 's/^/    /' "$W/out"; fails=$((fails + 1)); fi
}

# ---- The pack, unpacked ---------------------------------------------------------
T=$W/t
rm -rf "$T"
mkdir -p "$T/apps/node" "$T/home"
python3 - "$LAPP" "$T/apps/node" <<'EOF'
import sys, zipfile
zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])
EOF
P=$T/apps/node
L=$W/leptos-node
mv "$P/bin/node" "$L"

# ---- LeptOS's bin/node --------------------------------------------------------------
check "starts through /lib/ld.so" sh -c "readelf -l '$L' | grep -q 'interpreter: /lib/ld.so'"
needed=$(readelf -d "$L" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | sort | tr '\n' ' ')
check "needs only libc ($needed)" test "$needed" = "libc.so.2 "
nm -D --undefined-only "$L" | awk '{print $2}' | sed 's/@.*//' | sort -u > "$W/imports"
for n in $needed; do nm -D --defined-only "$DK/lib/${n%%.so*}.so" | awk '{print $3}'; done \
    | sed 's/@.*//' | sort -u > "$W/exports"
# Weak imports (w) may be missing: the program checks them first.
nm -D --undefined-only "$L" | awk '$1 == "w" {print $2}' | sed 's/@.*//' | sort -u > "$W/weak"
check "its $(wc -l < "$W/imports") imports are libc's exports" \
    sh -c "comm -23 '$W/imports' '$W/exports' | comm -23 - '$W/weak' | sed 's/^/missing: /' > '$W/missing'; cat '$W/missing'; [ ! -s '$W/missing' ]"
# socketpair fails on LeptOS. libuv's uv_socketpair names it (and comes with
# libuv's TCP code); nothing of Node's may call either.
check "nothing calls socketpair or uv_socketpair" sh -c "find '$SRC/out/Release/obj' -name '*.o' | xargs nm -A 2>/dev/null | grep -wE 'U (socketpair|uv_socketpair)' > '$W/sp'; cat '$W/sp'; [ ! -s '$W/sp' ]"
check "exports posix_stack_size (libc reads it)" sh -c "nm -D --defined-only '$L' | grep -qw posix_stack_size"
check "the pack holds what its manifest lists" sh -c "python3 -c \"
import json, sys, zipfile
z = set(zipfile.ZipFile('$LAPP').namelist()) - {'manifest.json', 'SHA256SUMS', 'SHA256SUMS.minisig'}
m = {f['path'] for f in json.load(open('$P/manifest.json'))['files']}
sys.exit(z != m)\""

# ---- libuv with its LeptOS paths, for this machine ------------------------------------
# As ports/libuv/test/run_host_tests.sh builds it; host_syscalls.o goes into
# libuv.a, so whatever links libuv has LeptOS's system calls' stand-ins.
UVH=$W/libuv
if [ ! -f "$UVH/lib/libuv.a" ] || [ "$DK/ports/libuv/leptos.patch" -nt "$UVH/lib/libuv.a" ]; then
    rm -rf "$UVH" && mkdir -p "$UVH/src"
    (cd "$DK/ports/libuv/upstream" && tar --exclude=.git -cf - .) | tar -x -C "$UVH/src"
    cat > "$UVH/host.cmake" <<EOF
set(CMAKE_SYSTEM_NAME Generic)
set(LEPTOS TRUE)
set(CMAKE_C_COMPILER gcc)
set(CMAKE_C_FLAGS_INIT "-D_GNU_SOURCE -D__LeptOS__ -DUV__LEPTOS_HOST_TEST -idirafter $DK/include -pthread")
EOF
    cmake -S "$UVH/src" -B "$UVH/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="$UVH/host.cmake" -DLIBUV_BUILD_SHARED=OFF \
        -DLIBUV_BUILD_TESTS=OFF -DCMAKE_INSTALL_PREFIX="$UVH" >/dev/null
    ninja -C "$UVH/build" install >/dev/null
    gcc -c -O2 -idirafter "$DK/include" -o "$UVH/host_syscalls.o" "$DK/ports/libuv/test/host_syscalls.c"
    ar rcs "$UVH/lib/libuv.a" "$UVH/host_syscalls.o"
fi

# ---- Node for this machine, with LeptOS's paths ---------------------------------------
B=$W/node
if [ ! -f "$B/.copied" ] || [ "$SRC/.leptos-configured" -nt "$B/.copied" ]; then
    rm -rf "$B" && mkdir -p "$B"
    (cd "$SRC" && tar --exclude=./out --exclude=./.git -cf - .) | tar -x -C "$B"
    touch "$B/.copied"
fi
cd "$B"
mkdir -p "$W/bin"
ln -sf "$(command -v python3)" "$W/bin/python"
PATH="$W/bin:$PATH"
export PATH
if [ ! -f out/Release/build.ninja ]; then
    # build.sh's options (.leptos-options), but cross-compiling's and libuv's.
    set -- $(tr ' ' '\n' < .leptos-options | grep -vE '^--(cross-compiling|dest-os=|dest-cpu=|shared-libuv-includes=|shared-libuv-libpath=)')
    PKG_CONFIG_PATH="$UVH/lib/pkgconfig" CPPFLAGS="-D__LeptOS__" \
        ./configure "$@" --shared-libuv-includes="$UVH/include" \
        --shared-libuv-libpath="$UVH/lib" >/dev/null
    sed -i "s/'v8_enable_webassembly': 1/'v8_enable_webassembly': 0/" config.gypi
    CPPFLAGS="-D__LeptOS__" python3 tools/gyp_node.py -f ninja >/dev/null
fi
[ ! "$UVH/lib/libuv.a" -nt out/Release/node ] || rm -f out/Release/node
ninja -C out/Release -j "$JOBS" node > "$W/ninja.log" 2>&1 || { tail -30 "$W/ninja.log"; exit 1; }
N=$B/out/Release/node
cp "$N" "$P/bin/node"

# ---- The pack, run ---------------------------------------------------------------------
cd "$T"
# As on LeptOS, memory is never writable and executable at once (wx.c).
gcc -O2 -shared -fPIC -o "$W/wx.so" "$DK/ports/v8/test/wx.c"
run() {     # run COMMAND...: in the pack's world, with 32 descriptors at most
    ( ulimit -n 32; env -i LD_PRELOAD="$W/wx.so" HOME="$T/home" PATH=/usr/bin:/bin TERM=dumb LEPTOS_PATHS=1 "$@" )
}
check "starts, saying nothing" sh -c "[ -z \"\$( (ulimit -n 32; env -i HOME='$T/home' '$P/bin/node' -e 0) 2>&1)\" ]"
run "$P/bin/node" "$HERE/checks.js" "$B/test/fixtures" || fails=$((fails + 1))
for range in 16 3; do
    check "the JIT, with $range MB for code" sh -c "(ulimit -n 32; LD_PRELOAD='$W/wx.so' '$P/bin/node' --allow-natives-syntax --expose-gc --code-range-size=$range '$DK/ports/v8/test/jit.js') > '$W/jit' 2>&1; cat '$W/jit'; grep -q '^0 failed' '$W/jit' && ! grep -q '^wx:' '$W/jit'"
done
# What a script has to work with: LeptOS gives 32 descriptors, and node
# holds some from the start (libuv's wake-up pipes, two descriptors each
# without eventfd; stdio).
check "holds at most 17 descriptors when it starts" sh -c "n=\$( (ulimit -n 32; '$P/bin/node' -e 'console.log(require(\"fs\").readdirSync(\"/proc/self/fd\").length - 1)') ); echo \$n; [ \$n -le 17 ]"

# The REPL on a terminal: a sum, and the history file.
check "the REPL on a terminal, with history" python3 - "$P/bin/node" "$T/home" <<'EOF'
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
ok = read_until(b"> ")
os.write(fd, b"6 * 7\r")
ok = ok and read_until(b"42")
os.write(fd, b".exit\r")
os.waitpid(pid, 0)
ok = ok and os.path.exists(os.path.join(home, ".node_repl_history"))
if not ok:
    print(out.decode(errors="replace")[-600:])
sys.exit(not ok)
EOF

# ---- Node's own tests -----------------------------------------------------------------
if [ "$SUITE" = suite ]; then
    cd "$B"
    # suite.skip: "parallel/test-name  reason" lines.
    skip=$(sed -n 's/^\(parallel\/[^ ]*\|sequential\/[^ ]*\).*/\1/p' "$HERE/suite.skip" | tr '\n' ',' | sed 's/,$//')
    LD_PRELOAD="$W/wx.so" python3 tools/test.py -j "$JOBS" --mode=release --shell="$N" -p tap --timeout=360 \
        --skip-tests="$skip" parallel sequential > "$W/suite.tap" 2>&1 || true
    pass=$(grep -c '^ok ' "$W/suite.tap" || true)
    failn=$(grep -c '^not ok ' "$W/suite.tap" || true)
    echo "Node's tests: $pass pass, $failn fail"
    grep '^not ok ' "$W/suite.tap" | sed 's/^/    /' | head -50
    [ "$failn" = 0 ] || fails=$((fails + 1))
fi

echo "$fails failed"
exit "$fails"
