#!/bin/sh
# build.sh - CPython 3.13 for LeptOS, as a pack (python.lapp): bin/python3,
# run as /apps/python/bin/python3 once the pack is installed, with the
# standard library in lib/python313.zip.
#
#   ./build.sh            fetch, patch, build: python.lapp
#   ./build.sh clean      remove what it made
#
# Needs curl, git, gcc, binutils and make (configure and make need a Unix
# shell): run it on Linux or in WSL. A cross build needs a Python of the
# same version on the build machine: build.sh builds one first, into
# $BUILD/host (some minutes, once). The pack is signed with $PACK_KEY
# (default ~/.config/leptos/pack.key) if that exists (docs/pack_keys.md).
# test/run_host_tests.sh checks what this builds (README.md, "Tests").
#
# BUILD (default: ./build) holds both builds; on WSL, a folder in WSL's own
# file system (BUILD=/tmp/cpython-build) builds several times faster than
# one on a Windows drive. JOBS (default: every CPU) limits compile jobs.
set -e

VERSION=3.13.18
SERIES=3.13
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
SRC=$HERE/upstream
BUILD=${BUILD:-$HERE/build}
JOBS=${JOBS:-$(nproc)}
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}

if [ "$1" = clean ]; then
    rm -rf "$SRC" "$BUILD" "$HERE/python.lapp" "$HERE/pack"
    exit 0
fi

# ---- Source ------------------------------------------------------------
if [ ! -d "$SRC" ]; then
    mkdir -p "$SRC"
    fetch_tar "https://www.python.org/ftp/python/$VERSION/Python-$VERSION.tar.xz" \
        abb0102e6d4ae027509bcb82327d9dd85515b44a3ba8ad538cfc5e9847029f68 "$SRC" --strip-components=1
    ( cd "$SRC" && git init -q && git config core.autocrlf false && git add -A && \
      git -c user.name=build -c user.email=build@localhost commit -qm "CPython $VERSION" )
fi
cd "$SRC"
# A folder that is not its own repository would be taken as a folder of
# the devkit's, and git apply would skip every path in it, saying nothing.
[ "$(git rev-parse --show-toplevel 2>/dev/null)" = "$(pwd -P)" ] || {
    echo "build.sh: $SRC is not a git repository: ./build.sh clean, then again" >&2; exit 1; }
if git apply --check "$HERE/leptos.patch" 2>/dev/null; then
    git apply "$HERE/leptos.patch"
elif ! git apply --reverse --check "$HERE/leptos.patch" 2>/dev/null; then
    echo "build.sh: leptos.patch applies neither way to $SRC: is it CPython $VERSION?" >&2
    exit 1
fi                                      # (else: already applied)
cp "$HERE/_leptos.c" "$SRC/Modules/_leptos.c"
# (Setup.local: into the build folder, below; makesetup reads it from there.)

# ---- The build machine's Python ---------------------------------------------
HOSTPY=$BUILD/host/install/bin/python$SERIES
if [ ! -x "$HOSTPY" ]; then
    rm -rf "$BUILD/host"
    mkdir -p "$BUILD/host"
    cd "$BUILD/host"
    "$SRC/configure" --prefix="$BUILD/host/install" --without-ensurepip \
        --disable-test-modules >/dev/null
    make -j"$JOBS" >/dev/null
    make install >/dev/null
fi

# ---- Libraries for the standard library ------------------------------------
# Static, built into bin/python3: bzip2 (bz2), xz (lzma), and from the
# devkit's ports SQLite (sqlite3) and ncurses (curses, and the REPL's line
# editing and history). zlib and libffi (ctypes) are LeptOS's own.
BZIP2=1.0.8
XZ=5.8.1
D=$BUILD/deps
fresh cpython-3.13 "$D"
if [ ! -f "$D/lib/libbz2.a" ]; then
    rm -rf "$D/bzip2" && mkdir -p "$D/bzip2" "$D/lib" "$D/include"
    fetch_tar "https://sourceware.org/pub/bzip2/bzip2-$BZIP2.tar.gz" \
        ab5a03176ee106d3f0fa90e381da478ddae405918153cca248e682cd0c4a2269 "$D/bzip2" --strip-components=1
    ( cd "$D/bzip2" && for f in blocksort huffman crctable randtable compress decompress bzlib; do
          "$DK/bin/leptos-cc" -O2 -D_FILE_OFFSET_BITS=64 -c $f.c -o $f.o || exit 1
      done && ar rcs "$D/lib/libbz2.a" *.o && cp bzlib.h "$D/include/" )
fi
if [ ! -f "$D/lib/liblzma.a" ]; then
    rm -rf "$D/xz" && mkdir -p "$D/xz"
    fetch_tar "https://github.com/tukaani-project/xz/releases/download/v$XZ/xz-$XZ.tar.gz" \
        507825b599356c10dca1cd720c9d0d0c9d5400b9de300af00e4d1ea150795543 "$D/xz" --strip-components=1
    ( cd "$D/xz" && ./configure --host=x86_64-leptos-linux-gnu --build="$(build-aux/config.guess)" \
          CC="$DK/bin/leptos-cc" --prefix="$D" --disable-shared --enable-static \
          --disable-xz --disable-xzdec --disable-lzmadec --disable-lzmainfo \
          --disable-lzma-links --disable-scripts --disable-doc --disable-nls >/dev/null && \
      make -j"$JOBS" -C src/liblzma >/dev/null && make -C src/liblzma install >/dev/null )
fi
SQ=$DK/ports/sqlite/dist
use_port sqlite ports/sqlite/dist/lib/libsqlite3.a
NC=$DK/ports/ncurses/dist
use_port ncurses ports/ncurses/dist/lib/libncursesw.a

# ---- LeptOS's Python -----------------------------------------------------------
# config.site says why --host is linux, and what each answer is for.
# configure again for a new LeptOS (fresh), or when the answers changed.
# MAP: asserts name source files, not where they are on this machine.
L=$BUILD/leptos
MAP="-ffile-prefix-map=$SRC/="
fresh cpython-3.13 "$L"
cd "$L"
if [ ! -f Makefile ] || [ "$HERE/config.site" -nt config.status ]; then
    rm -f config.cache
    LEPTOS_DEVKIT=$DK CONFIG_SITE=$HERE/config.site \
    BZIP2_CFLAGS="-I$D/include" BZIP2_LIBS="$D/lib/libbz2.a" \
    LIBLZMA_CFLAGS="-I$D/include" LIBLZMA_LIBS="$D/lib/liblzma.a" \
    LIBSQLITE3_CFLAGS="-I$SQ/include" LIBSQLITE3_LIBS="-L$SQ/lib -lsqlite3" \
    CURSES_CFLAGS="-I$NC/include -I$NC/include/ncursesw" CURSES_LIBS="$NC/lib/libncursesw.a" \
    PANEL_CFLAGS="-I$NC/include -I$NC/include/ncursesw" PANEL_LIBS="$NC/lib/libpanelw.a $NC/lib/libncursesw.a" \
    "$SRC/configure" --host=x86_64-leptos-linux-gnu --build="$("$SRC/config.guess")" \
        --with-build-python="$HOSTPY" \
        CC="$DK/bin/leptos-cc" AR=ar READELF=readelf \
        --prefix=/apps/python --disable-shared --disable-ipv6 \
        --without-mimalloc --without-ensurepip --disable-test-modules \
        --without-system-libmpdec --without-system-expat \
        --without-doc-strings --with-lto=no
    grep -q '^\*static\*' Modules/Setup.stdlib || {
        echo "build.sh: Modules/Setup.stdlib is not *static*: config.site was not read" >&2; exit 1; }
fi
# Setup.local goes into the Makefile, and a make that changes its own Makefile
# goes on with the old one: that first.
cmp -s "$HERE/Setup.local" Modules/Setup.local || cp "$HERE/Setup.local" Modules/Setup.local
make Makefile > /dev/null
# getpath keeps the source folder (VPATH) for a Python run from its build
# folder, which this one never is.
grep -q "DVPATH='\"/build\"'" Makefile ||
    sed -i "s|-DVPATH='\"\$(VPATH)\"'|-DVPATH='\"/build\"'|" Makefile
[ "$(cat .leptos-map 2>/dev/null)" = "$MAP" ] || { make clean > /dev/null; echo "$MAP" > .leptos-map; }
make -j"$JOBS" CFLAGS_NODIST="$MAP" python
# What was left out, and why (missing, disabled, n/a).
make checksharedmods 2>&1 | sed -n '/^The following modules/,$p'

# ---- The standard library, compiled, in one zip ----------------------------
# A pack holds at most 256 files; Python finds lib/python313.zip on its own
# (it is in sys.path, and getpath takes it as the landmark that says where
# the prefix is). In it: what `make install` puts in lib/python3.13, but
# compiled (.pyc, no sources), and without what can't run on LeptOS or is
# only for CPython's own tests and tools.
STAGE=$BUILD/stage
rm -rf "$STAGE"
make -s DESTDIR="$STAGE" libinstall >/dev/null 2>&1 || make DESTDIR="$STAGE" libinstall
P=$STAGE/apps/python/lib/python$SERIES
( cd "$P" && rm -rf test idlelib tkinter turtledemo turtle.py ensurepip \
      lib-dynload site-packages config-$SERIES-* __phello__ \
      _pyrepl/windows_console.py )
find "$P" -name __pycache__ -prune -exec rm -rf {} +
# sysconfig: the compiler by name, no folders of this machine.
sed -i "s|$DK/bin/||g; s|$BUILD|/build|g; s|$DK|/devkit|g" "$P"/_sysconfigdata_*.py
# Tracebacks name a module by where it is on LeptOS: in the zip.
"$HOSTPY" -m compileall -q -b -j"$JOBS" --invalidation-mode unchecked-hash \
    -s "$P" -p /apps/python/lib/python313.zip "$P" >/dev/null
find "$P" -name '*.py' -delete
# The same zip for the same files: sorted, and every date the same.
mkdir -p "$BUILD/zip"
"$HOSTPY" - "$P" "$BUILD/zip/python313.zip" <<'PYZIP'
import os, sys, zipfile
top, out = sys.argv[1], sys.argv[2]
names = sorted(os.path.relpath(os.path.join(d, f), top)
               for d, _, fs in os.walk(top) for f in fs)
with zipfile.ZipFile(out, "w") as z:
    for n in names:
        info = zipfile.ZipInfo(n, (2026, 1, 1, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        info.external_attr = 0o644 << 16
        with open(os.path.join(top, n), "rb") as f:
            z.writestr(info, f.read(), compresslevel=9)
PYZIP

# ---- python.lapp -----------------------------------------------------------
# lib/python3.13/lib-dynload: getpath's landmark for exec_prefix (every
# module is in the binary, so it stays empty but for a note). site-packages:
# in the pack, read-only; a user's own packages go in ~/.local (site.py's
# user site).
cd "$HERE"
rm -rf pack
mkdir -p pack
strip -o pack/python3 "$L/python"
echo "Every extension module is built into bin/python3: nothing loads from here." > pack/lib-dynload.txt
echo "Read-only, in the pack: your packages go in ~/.local/lib/python3.13/site-packages." > pack/site-packages.txt
cp "$SRC/LICENSE" pack/LICENSE
if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
PACK_KEY=$KEY "$DK/bin/mkpack" python.lapp manifest.json \
    bin/python3=pack/python3 \
    lib/python313.zip="$BUILD/zip/python313.zip" \
    lib/python$SERIES/lib-dynload/README=pack/lib-dynload.txt \
    lib/python$SERIES/site-packages/README=pack/site-packages.txt \
    doc/python/LICENSE=pack/LICENSE
rm -rf pack
if [ -n "$KEY" ]; then
    echo "python.lapp: signed with $KEY"
else
    echo "python.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
fi
