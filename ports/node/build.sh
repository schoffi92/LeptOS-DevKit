#!/bin/sh
# build.sh - Node.js 16 for LeptOS: node.lapp, with V8 9.4 and its JIT (as
# in ports/v8) and libuv 1.53 (ports/libuv) under it. See ports/node/README.md.
#
#   ./build.sh            fetch, patch, configure, build, pack
#   ./build.sh clean      remove what it made
#
# Needs: libc++ in the devkit (ports/libcxx/build.sh), g++ 9+, python3
# (3.6 to 3.11: Node 16's configure takes no newer one),
# ninja, curl, about 5 GB of disk and an hour or two on 12 cores. libuv is
# built first (ports/libuv/build.sh) if its dist/ is missing.
#
# Environment: WORK, where the sources and the build go (default ./work;
# on WSL, a folder in Linux's own file system is several times faster than
# one under /mnt: WORK=$HOME/node-work ./build.sh). JOBS: compile jobs.
set -e

NODE_VERSION=v16.20.2             # V8 9.4.146.26, the one ports/v8 has
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
WORK=${WORK:-$HERE/work}
SRC=$WORK/node-$NODE_VERSION
OUT=$SRC/out/Release
UV=$DK/ports/libuv/dist
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}
JOBS=${JOBS:-$(nproc)}

if [ "$1" = clean ]; then
    rm -rf "$WORK" "$HERE/node.lapp" "$HERE/stage"
    exit 0
fi

use_port libcxx lib/libc++.a
use_port libuv ports/libuv/dist/lib/libuv.a

# ---- Sources -----------------------------------------------------------
mkdir -p "$WORK"
if [ ! -f "$SRC/.fetched" ]; then
    rm -rf "$SRC"
    echo "fetching node-$NODE_VERSION"
    fetch_tar "https://nodejs.org/dist/$NODE_VERSION/node-$NODE_VERSION.tar.xz" \
        576f1a03c455e491a8d132b587eb6b3b84651fc8974bb3638433dd44d22c8f49 "$WORK"
    # A repository of the source as it came, for git apply.
    ( cd "$SRC" && git init -q && git add -f -A . && \
      git -c user.name=build -c user.email=build@localhost commit -qm "node $NODE_VERSION" )
    touch "$SRC/.fetched"
fi
cd "$SRC"
[ "$(git rev-parse --show-toplevel 2>/dev/null)" = "$(pwd -P)" ] || {
    echo "build.sh: $SRC is not a git repository: ./build.sh clean, then again" >&2; exit 1; }
# V8's patch is ports/v8's (the same V8, from the same tarball); Node's own
# is here.
for p in "$DK/ports/v8/leptos.patch" "$HERE/leptos.patch"; do
    [ -s "$p" ] || continue
    if git apply --check "$p" 2>/dev/null; then
        git apply "$p"
    elif ! git apply --reverse --check "$p" 2>/dev/null; then
        echo "build.sh: $p does not apply" >&2; exit 1
    fi
done
# What LeptOS lacks (leptos.cc) and the resource limits' names
# (include/sys/resource.h), for node.gyp's node_leptos.
mkdir -p src/leptos
cp "$HERE/leptos.cc" src/leptos/
cp -R "$HERE/include" src/leptos/

# gyp's files run "python"; Ubuntu has python3 only.
mkdir -p "$WORK/bin"
ln -sf "$(command -v python3)" "$WORK/bin/python"
PATH="$WORK/bin:$PATH"
export PATH

# ---- Configure ---------------------------------------------------------
# Tools that run during the build (torque, mksnapshot, js2c) are built for
# this machine, node itself for LeptOS. gyp reads the compilers now.
# leptos-c++ for C too: it takes .S files (V8's embedded.S), leptos-cc not.
CC_target="$DK/bin/leptos-c++" CXX_target="$DK/bin/leptos-c++"
LINK_target="$DK/bin/leptos-c++" AR_target=ar
CC_host=gcc CXX_host=g++ LINK_host=g++ AR_host=ar
export CC_target CXX_target LINK_target AR_target CC_host CXX_host LINK_host AR_host
PKG_CONFIG_PATH="$UV/lib/pkgconfig"
export PKG_CONFIG_PATH
set -- --ninja --dest-os=linux --dest-cpu=x64 --cross-compiling \
    --without-intl --without-inspector --openssl-no-asm \
    --without-npm --without-corepack --without-dtrace --without-etw \
    --without-node-snapshot --without-node-code-cache \
    --shared-libuv --shared-libuv-includes="$UV/include" \
    --shared-libuv-libpath="$UV/lib"
fresh node "$OUT"           # (-MMD does not name LeptOS's headers)
# Again only when these options change (or node.gyp, with the patch).
STAMP="$* $CC_target $(cat "$DK/ports/v8/leptos.patch" "$HERE/leptos.patch" | cksum)"
if [ ! -f "$OUT/build.ninja" ] || [ "$(cat .leptos-configured 2>/dev/null)" != "$STAMP" ]; then
    ./configure "$@"
    # No WebAssembly: ports/v8/README.md.
    sed -i "s/'v8_enable_webassembly': 1/'v8_enable_webassembly': 0/" config.gypi
    python3 tools/gyp_node.py -f ninja -Dnode_leptos=true
    # The code generators' actions are in both toolsets and write the same
    # files: keep the host's only (ports/v8/dedup-ninja.py).
    python3 "$DK/ports/v8/dedup-ninja.py" "$OUT"
    echo "$STAMP" > .leptos-configured
    echo "$*" > .leptos-options         # for test/run_host_tests.sh
fi

# ---- Build -------------------------------------------------------------
# ninja does not know libuv.a (it comes as -luv) nor the C++ library:
# relink when they changed.
for l in "$UV/lib/libuv.a" "$DK/lib/libc++.a" "$DK/lib/libc++abi.a" "$DK/lib/libunwind.a"; do
    [ ! "$l" -nt "$OUT/node" ] || rm -f "$OUT/node"
done
# process.config is in the program: no folders of this machine in it.
if grep -q "$DK" config.gypi; then sed -i "s|$DK|/devkit|g" config.gypi; fi
ninja -C "$OUT" -j "$JOBS" node

# ---- node.lapp ---------------------------------------------------------
# One program (Node's own JavaScript is compiled into it) and its licence.
cd "$HERE"
rm -rf stage
mkdir -p stage
strip -o stage/node "$OUT/node"
cp "$SRC/LICENSE" stage/LICENSE
if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
PACK_KEY=$KEY "$DK/bin/mkpack" node.lapp manifest.json \
    bin/node=stage/node doc/node/LICENSE=stage/LICENSE
rm -rf stage
if [ -n "$KEY" ]; then
    echo "node.lapp: signed with $KEY"
else
    echo "node.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
fi
