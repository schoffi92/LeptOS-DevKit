#!/bin/sh
# build.sh - V8 9.4 for LeptOS: the d8 shell (d8.lapp), and V8's static
# libraries and headers for programs that embed it (dist/). V8 comes from
# Node.js 16's source tarball, which has it with gyp build files: no
# depot_tools, no gclient. See ports/v8/README.md.
#
#   ./build.sh            fetch, patch, build, pack
#   ./build.sh clean      remove what it made
#
# Needs: libc++ in the devkit (ports/libcxx/build.sh), g++ 9+, python3
# (3.6 to 3.11: Node 16's configure takes no newer one),
# ninja, curl, about 3 GB of disk and an hour on 12 cores.
#
# V8 is built with its JIT, which writes code first and then makes it
# executable (README.md), without WebAssembly, pointer compression, Intl or the inspector.
#
# Environment: WORK, where the sources and the build go (default ./work;
# on WSL, a folder in Linux's own file system is several times faster than
# one under /mnt: WORK=$HOME/v8-work ./build.sh).
set -e

NODE_VERSION=v16.20.2             # V8 9.4.146.26
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
WORK=${WORK:-$HERE/work}
SRC=$WORK/node-$NODE_VERSION
OUT=$SRC/out-d8/out-d8/Release
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}

if [ "$1" = clean ]; then
    rm -rf "$WORK" "$HERE/dist" "$HERE/d8.lapp"
    exit 0
fi

use_port libcxx lib/libc++.a

# ---- Sources -----------------------------------------------------------
mkdir -p "$WORK"
if [ ! -f "$SRC/.fetched" ]; then
    rm -rf "$SRC"
    echo "fetching node-$NODE_VERSION"
    fetch_tar "https://nodejs.org/dist/$NODE_VERSION/node-$NODE_VERSION.tar.xz" \
        576f1a03c455e491a8d132b587eb6b3b84651fc8974bb3638433dd44d22c8f49 "$WORK"
    # A repository of what the patch changes, for git apply.
    ( cd "$SRC" && git init -q && git add -f deps/v8 tools/v8_gypfiles common.gypi && \
      git -c user.name=build -c user.email=build@localhost commit -qm "node $NODE_VERSION: V8 and its gyp files" )
    touch "$SRC/.fetched"
fi
cd "$SRC"
[ "$(git rev-parse --show-toplevel 2>/dev/null)" = "$(pwd -P)" ] || {
    echo "build.sh: $SRC is not a git repository: ./build.sh clean, then again" >&2; exit 1; }
if git apply --check "$HERE/leptos.patch" 2>/dev/null; then
    git apply "$HERE/leptos.patch"
elif ! git apply --reverse --check "$HERE/leptos.patch" 2>/dev/null; then
    echo "build.sh: leptos.patch does not apply" >&2; exit 1
fi

# gyp's files run "python"; Ubuntu has python3 only.
mkdir -p "$WORK/bin"
ln -sf "$(command -v python3)" "$WORK/bin/python"
export PATH="$WORK/bin:$PATH"

# ---- Configure ---------------------------------------------------------
# Node's configure writes config.gypi (V8's options); tools such as
# mksnapshot and torque are built for this machine (the host), the rest for
# LeptOS (the target).
set -- --dest-os=linux --dest-cpu=x64 --cross-compiling \
    --without-intl --without-inspector \
    --without-ssl --without-npm --without-corepack --without-dtrace --without-etw \
    --without-node-snapshot --without-node-code-cache
if [ ! -f config.gypi ] || [ "$(cat .leptos-options 2>/dev/null)" != "$*" ]; then
    ./configure "$@" >/dev/null
    # WebAssembly's code is written while it runs: leave it out.
    sed -i "s/'v8_enable_webassembly': 1/'v8_enable_webassembly': 0/" config.gypi
    echo "$*" > .leptos-options
fi
fresh v8 "$OUT"             # (-MMD does not name LeptOS's headers)
export CC_target="$DK/bin/leptos-c++" CXX_target="$DK/bin/leptos-c++" \
       LINK_target="$DK/bin/leptos-c++" AR_target=ar \
       CC_host=gcc CXX_host=g++ LINK_host=g++ AR_host=ar
python3 tools/gyp/gyp_main.py -f ninja -I common.gypi -I config.gypi --depth=. \
    --generator-output=out-d8 -Goutput_dir=out-d8 \
    -Dcomponent=static_library -Dlibrary=static_library tools/v8_gypfiles/d8.gyp
# The code generators' actions are in both toolsets and write the same
# files: keep the host's only (or every build rebuilds everything).
python3 "$HERE/dedup-ninja.py" "$OUT"

# ---- Build -------------------------------------------------------------
# ninja does not know the C++ library: relink when it changed.
for l in "$DK/lib/libc++.a" "$DK/lib/libc++abi.a" "$DK/lib/libunwind.a"; do
    [ ! "$l" -nt "$OUT/d8" ] || rm -f "$OUT/d8"
done
ninja -C "$OUT" d8

# ---- d8.lapp and dist/ -------------------------------------------------
cd "$HERE"
strip -o d8.stripped "$OUT/d8"
if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
PACK_KEY=$KEY "$DK/bin/mkpack" d8.lapp manifest.json bin/d8=d8.stripped \
    share/doc/d8/LICENSE=LICENSE share/doc/d8/LICENSE.v8="$SRC/deps/v8/LICENSE.v8" \
    share/doc/d8/LICENSE.fdlibm="$SRC/deps/v8/LICENSE.fdlibm" \
    share/doc/d8/LICENSE.strongtalk="$SRC/deps/v8/LICENSE.strongtalk" \
    share/doc/d8/LICENSE.python="$SRC/deps/v8/third_party/v8/builtins/LICENSE" \
    share/doc/d8/LICENSE.zlib="$SRC/deps/v8/third_party/zlib/LICENSE"
rm -f d8.stripped

# For embedders: V8's headers, and its static libraries in one, libv8.a.
rm -rf dist
mkdir -p dist/lib
cp -R "$SRC/deps/v8/include" dist/include
LIBS=$(find "$OUT/obj/tools/v8_gypfiles" -name 'libv8_*.a' | sort)
{
    echo "create dist/lib/libv8.a"
    for l in $LIBS; do echo "addlib $l"; done
    echo save
    echo end
} | ar -M
ranlib dist/lib/libv8.a
echo "d8.lapp, dist/include, dist/lib/libv8.a: done"
[ -n "$KEY" ] || echo "d8.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
