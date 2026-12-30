#!/bin/sh
# build-leptos.sh - python.lapp, built on LeptOS itself (build.sh is for Linux
# and WSL, and says more about what is in it). Run by LeptOS's devkit, with
# CPython's source unpacked in upstream/ and patched (ports/README.md).
#
# config-leptos.h, config-leptos.c and sources-leptos.txt are what configure
# and make find out on Linux for LeptOS (ports/mk-leptos.sh). The rest goes as
# in CPython's own Makefile, which needs no other Python: _freeze_module turns
# four of the library's modules into C, _bootstrap_python with those in it the
# other frozen ones, and the finished python3 compiles the library.
# Its libraries bzip2, xz (liblzma) and SQLite are fetched here as well;
# ncurses comes from its pack.
set -e
. ../leptos.sh
P=/apps/python
rm -rf build pack python.lapp
mkdir -p build/gen/cpython build/get pack
check_leptos_cc
U=$PWD/upstream
G=$PWD/build/gen
NC=$(where ncurses)
[ -f "$NC/lib/libncursesw.a" ] || { echo "build-leptos.sh: install ncurses first (devkit install ncurses)" >&2; exit 1; }

# ---- Libraries -------------------------------------------------------------
# fetch NAME URL SHA256: unpacked in build/get/NAME
fetch() {
    echo "fetching $1"
    curl -fsSL -o "build/get/$1.tar.gz" "$2"
    [ "$(sha256sum "build/get/$1.tar.gz" | cut -d ' ' -f 1)" = "$3" ] || {
        echo "build-leptos.sh: $2: not the file it was" >&2; exit 1; }
    mkdir "build/get/$1"
    tar xzf "build/get/$1.tar.gz" -C "build/get/$1" --strip-components=1
    rm "build/get/$1.tar.gz"
}
# (xz and SQLite: as in ../xz and ../sqlite)
fetch bzip2 https://sourceware.org/pub/bzip2/bzip2-1.0.8.tar.gz \
    ab5a03176ee106d3f0fa90e381da478ddae405918153cca248e682cd0c4a2269
fetch xz https://github.com/tukaani-project/xz/releases/download/v5.8.5/xz-5.8.5.tar.gz \
    7393bd41ebac79c9817547f27b599a55db5574978f5902453f5a9e6665fec789
fetch sqlite https://www.sqlite.org/2026/sqlite-autoconf-3550000.tar.gz \
    1d9c4569215c99f8e8e1c4a8aa405a89105de45bb1ce010a6bfba9dfa74049e8

for f in blocksort huffman crctable randtable compress decompress bzlib; do
    echo "build/get/bzip2/$f.c"
done > build/bz2.list
compile bz2 build/bz2.list -O2 -w -D_FILE_OFFSET_BITS=64
archive libbz2.a bz2

mkdir build/gen/xz
cp ../xz/config-leptos.h build/gen/xz/config.h
X=$PWD/build/get/xz/src
L=$X/liblzma
{
    for f in physmem cgroup cpucores; do echo "build/get/xz/src/common/tuklib_$f.c"; done
    for f in check crc32_fast crc64_fast sha256; do echo "build/get/xz/src/liblzma/check/$f.c"; done
    for f in build/get/xz/src/liblzma/*/*.c; do
        case $f in */check/*|*/api/*|*_tablegen.c) ;; *) echo "$f" ;; esac
    done
} > build/lzma.list
compile lzma build/lzma.list -O2 -w -DHAVE_CONFIG_H -DTUKLIB_SYMBOL_PREFIX=lzma_ -I"$G/xz" \
    -I"$L/api" -I"$L/common" -I"$L/check" -I"$L/lz" -I"$L/rangecoder" -I"$L/lzma" -I"$L/delta" -I"$L/simple" \
    -I"$X/common"
archive liblzma.a lzma

printf '%s\n' build/get/sqlite/sqlite3.c ../sqlite/leptos.c > build/sqlite.list
compile sqlite build/sqlite.list -O2 -w -DSQLITE_THREADSAFE=1 -DSQLITE_MAX_MMAP_SIZE=0 -DHAVE_MREMAP=0 \
    -DHAVE_USLEEP=1 -DHAVE_LOCALTIME_R=1 -DHAVE_GMTIME_R=1 -DSQLITE_ENABLE_FTS5 -DSQLITE_ENABLE_RTREE \
    -DSQLITE_ENABLE_GEOPOLY -DSQLITE_ENABLE_MATH_FUNCTIONS -DSQLITE_ENABLE_DBSTAT_VTAB \
    -DSQLITE_ENABLE_COLUMN_METADATA -DSQLITE_ENABLE_STAT4 -Dfchmod=sqlite_leptos_fchmod \
    -Dfchown=sqlite_leptos_fchown -Dgethostname=sqlite_leptos_gethostname
archive libsqlite3.a sqlite

# ---- Python's own sources --------------------------------------------------
cp config-leptos.h build/gen/cpython/pyconfig.h
cp config-leptos.c build/gen/config.c
cp _leptos.c upstream/Modules/_leptos.c
part() { sed -n "s|^$1 |upstream/|p" sources-leptos.txt; }
py() {          # py DIR LIST option...
    _d=$1 _l=$2
    shift 2
    compile "$_d" "$_l" -std=c11 -O2 -w -DNDEBUG -DTHREAD_STACK_SIZE=0x800000 -DSSIZE_MAX=__LONG_MAX__ \
        -D_POSIX_THREAD_ATTR_STACKSIZE=200809L -I"$G/cpython" -I"$U/Include" -I"$U/Include/internal" \
        -I"$U/Include/internal/mimalloc" "$@"
}
# frozen.c and getpath.c are for later: they have the frozen modules in them.
{ part core | grep -v '/frozen\.c$'; echo build/gen/config.c; } > build/core.list
py core build/core.list -DPy_BUILD_CORE
part named | grep -v '/getpath\.c$' > build/named.list
echo upstream/Modules/getpath_noop.c >> build/named.list
echo upstream/Programs/_freeze_module.c >> build/named.list
py named build/named.list -DPy_BUILD_CORE '-DPLATFORM="linux"' '-DABIFLAGS=""' '-DSOABI="cpython-313"'
part decimal > build/decimal.list
py decimal build/decimal.list -DPy_BUILD_CORE_BUILTIN -I"$U/Modules/_decimal/libmpdec" -DCONFIG_64=1 -DANSI=1
part modules > build/modules.list
M=$U/Modules
py modules build/modules.list -DPy_BUILD_CORE_BUILTIN -D_BSD_SOURCE -D_DEFAULT_SOURCE -DUSE_ZLIB_CRC32 \
    -DUSE_NDBM -I"$M/_hacl/include" -I"$M/expat" -I"$M/_multiprocessing" -I"$M/_sqlite" -I"$M/_io" \
    -I"$PWD/build/get/bzip2" -I"$L/api" -I"$PWD/build/get/sqlite" -I"$NC/include" -I"$NC/include/ncursesw"

# All objects, but for python3's main(). (Not as libraries: they need each
# other, and TinyCC goes through a library once.)
for d in core decimal modules; do
    sed "s|.*/|build/$d/|; s|\.c\$|.o|" build/$d/list
done | grep -v '/python\.o$' > build/objects
B=build/named
OBJS="$B/getplatform.o $B/sysmodule.o $B/dynload_shlib.o $B/getbuildinfo.o"
LIBS="@build/objects build/libbz2.a build/liblzma.a
    build/libsqlite3.a $NC/lib/libpanelw.a $NC/lib/libncursesw.a -lz -lffi -lintl -lm"

# ---- The frozen modules ----------------------------------------------------
F=upstream/Python/frozen_modules
leptos-cc -o build/freeze $B/_freeze_module.o $B/getpath_noop.o $OBJS $LIBS
build/freeze getpath upstream/Modules/getpath.py $F/getpath.h
build/freeze importlib._bootstrap upstream/Lib/importlib/_bootstrap.py $F/importlib._bootstrap.h
build/freeze importlib._bootstrap_external upstream/Lib/importlib/_bootstrap_external.py \
    $F/importlib._bootstrap_external.h
build/freeze zipimport upstream/Lib/zipimport.py $F/zipimport.h

printf '%s\n' upstream/Modules/getpath.c upstream/Programs/_bootstrap_python.c > build/boot.list
py boot build/boot.list -DPy_BUILD_CORE -I"$U" "-DPREFIX=\"$P\"" "-DEXEC_PREFIX=\"$P\"" '-DVERSION="3.13"' \
    '-DVPATH="../upstream"' '-DPLATLIBDIR="lib"' '-DPYTHONFRAMEWORK=""'
leptos-cc -o build/_bootstrap_python build/boot/_bootstrap_python.o build/boot/getpath.o $OBJS $LIBS
# With this file beside it, a Python takes its library from VPATH.
echo lib > build/pybuilddir.txt
freeze() {
    build/_bootstrap_python upstream/Programs/_freeze_module.py "$1" "upstream/$2" "$F/$1.h"
}
for m in abc codecs io _collections_abc _sitebuiltins genericpath ntpath posixpath os site stat runpy __hello__; do
    freeze $m Lib/$m.py
done
freeze importlib.util Lib/importlib/util.py
freeze importlib.machinery Lib/importlib/machinery.py
freeze __phello__ Lib/__phello__/__init__.py
freeze __phello__.ham Lib/__phello__/ham/__init__.py
freeze __phello__.ham.eggs Lib/__phello__/ham/eggs.py
freeze __phello__.spam Lib/__phello__/spam.py
freeze frozen_only Tools/freeze/flag.py

# ---- python3 and its library -----------------------------------------------
echo upstream/Python/frozen.c > build/frozen.list
py frozen build/frozen.list -DPy_BUILD_CORE -I"$U"
leptos-cc -rdynamic -o build/python3 build/core/python.o build/frozen/frozen.o build/boot/getpath.o $OBJS $LIBS
strip -o pack/python3 build/python3
build/python3 -S mkzip-leptos.py upstream/Lib sysconfigdata-leptos.py \
    build/python313.zip

echo "Every extension module is built into bin/python3: nothing loads from here." > pack/lib-dynload.txt
echo "Read-only, in the pack: your packages go in ~/.local/lib/python3.13/site-packages." > pack/site-packages.txt
mkpack python.lapp manifest.json bin/python3=pack/python3 lib/python313.zip=build/python313.zip \
    lib/python3.13/lib-dynload/README=pack/lib-dynload.txt \
    lib/python3.13/site-packages/README=pack/site-packages.txt doc/python/LICENSE=upstream/LICENSE
rm -rf pack
