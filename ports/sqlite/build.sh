#!/bin/sh
# build.sh - SQLite for LeptOS: the library and its headers (dist/), the
# sqlite3 shell as a pack (sqlite3.lapp), run as /apps/sqlite3/bin/sqlite3
# once the pack is installed, and SQLite for Lua apps as a library pack
# (lsqlite.lapp): require "lsqlite".
#
#   ./build.sh            fetch, build: dist/ and both packs
#   ./build.sh install    and put the library in the devkit: include/sqlite3.h,
#                         include/sqlite3ext.h, lib/libsqlite3.a,
#                         lib/pkgconfig/sqlite3.pc
#   ./build.sh clean      remove what it made (not what it installed)
#
# Needs curl, gcc and binutils: run it on Linux or in WSL. The pack is
# signed with $PACK_KEY (default ~/.config/leptos/pack.key) if that exists
# (docs/pack_keys.md).
set -e

VERSION=3.55.0
TARBALL=sqlite-autoconf-3550000         # 3.55.0 as SQLite numbers it
YEAR=2026
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
SRC=$HERE/upstream
BUILD=$HERE/build
DIST=$HERE/dist
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}
MODE=$1

if [ "$MODE" = clean ]; then
    rm -rf "$SRC" "$BUILD" "$DIST" "$HERE/sqlite3.lapp" "$HERE/lsqlite.lapp" "$HERE/pack"
    exit 0
fi

# ---- Source: the amalgamation, sqlite3.c and shell.c --------------------------
if [ ! -f "$SRC/sqlite3.c" ]; then
    rm -rf "$SRC"
    mkdir -p "$SRC"
    fetch_tar "https://www.sqlite.org/$YEAR/$TARBALL.tar.gz" \
        1d9c4569215c99f8e8e1c4a8aa405a89105de45bb1ce010a6bfba9dfa74049e8 "$SRC" --strip-components=1
fi

# ---- Build -------------------------------------------------------------
# HAVE_MREMAP=0: gcc says __linux__, and SQLite would take Linux's mremap.
# SQLITE_MAX_MMAP_SIZE=0: no memory-mapped I/O; LeptOS maps a file only as
# a copy. fchmod, fchown, gethostname: leptos.c.
# SQLITE_THREADSAFE=1: LeptOS has threads. Extensions load with dlopen
# (a leptos-cc -shared object).
FLAGS="-O2 -DSQLITE_THREADSAFE=1 -DSQLITE_MAX_MMAP_SIZE=0 -DHAVE_MREMAP=0 \
 -DHAVE_USLEEP=1 -DHAVE_LOCALTIME_R=1 -DHAVE_GMTIME_R=1 \
 -DSQLITE_ENABLE_FTS5 -DSQLITE_ENABLE_RTREE -DSQLITE_ENABLE_GEOPOLY \
 -DSQLITE_ENABLE_MATH_FUNCTIONS -DSQLITE_ENABLE_DBSTAT_VTAB \
 -DSQLITE_ENABLE_COLUMN_METADATA -DSQLITE_ENABLE_STAT4 \
 -Dfchmod=sqlite_leptos_fchmod -Dfchown=sqlite_leptos_fchown \
 -Dgethostname=sqlite_leptos_gethostname"
# MAP: messages name source files, not where they are on this machine.
MAP="-ffile-prefix-map=$SRC/="
rm -rf "$BUILD"
mkdir -p "$BUILD"
cd "$BUILD"
# -fPIC: so that it can go into a shared object too, as lsqlite.so
# (in the background: shell.c below is compiled meanwhile)
"$DK/bin/leptos-cc" $FLAGS $MAP -fPIC -c "$SRC/sqlite3.c" -o sqlite3.o &
library=$!
"$DK/bin/leptos-cc" $FLAGS $MAP -c "$SRC/shell.c" -o shell.o
wait $library
"$DK/bin/leptos-cc" -O2 -fPIC -c "$HERE/leptos.c" -o leptos.o
ar rcs libsqlite3.a sqlite3.o leptos.o
# The shell: its SQL parser recurses, so a bigger stack than LeptOS's 16 KiB.
echo 'const unsigned long posix_stack_size = 1024 * 1024;' > stack.c
"$DK/bin/leptos-cc" -O2 -c stack.c -o stack.o
"$DK/bin/leptos-cc" -o sqlite3 shell.o stack.o libsqlite3.a -lm
# The Lua module; only luaopen_lsqlite is seen from outside.
"$DK/bin/leptos-cc" -O2 -Wall -Wextra -fPIC -I"$SRC" -c "$HERE/lsqlite.c" -o lsqlite.o
"$DK/bin/leptos-cc" -shared -Wl,--exclude-libs,ALL -o lsqlite.so lsqlite.o libsqlite3.a -lm
if nm -D --undefined-only lsqlite.so | grep sqlite3_; then
    echo "build.sh: SQLite is not in lsqlite.so" >&2; exit 1
fi

# ---- dist/: the library for programs of yours ---------------------------
rm -rf "$DIST"
mkdir -p "$DIST/include" "$DIST/lib/pkgconfig"
cp "$SRC/sqlite3.h" "$SRC/sqlite3ext.h" "$DIST/include/"
cp libsqlite3.a "$DIST/lib/"
cat > "$DIST/lib/pkgconfig/sqlite3.pc" <<EOF
prefix=\${pcfiledir}/../..
libdir=\${prefix}/lib
includedir=\${prefix}/include

Name: SQLite
Description: SQL database engine
Version: $VERSION
Libs: -L\${libdir} -lsqlite3
Libs.private: -lm
Cflags: -I\${includedir}
EOF

port_made sqlite

# ---- sqlite3.lapp ----------------------------------------------------------
cd "$HERE"
rm -rf pack
mkdir -p pack
strip -o pack/sqlite3 "$BUILD/sqlite3"
strip --strip-unneeded -o pack/lsqlite.so "$BUILD/lsqlite.so"
if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
PACK_KEY=$KEY "$DK/bin/mkpack" sqlite3.lapp manifest.json bin/sqlite3=pack/sqlite3 \
    share/doc/sqlite3/LICENSE=LICENSE
PACK_KEY=$KEY "$DK/bin/mkpack" lsqlite.lapp lsqlite.json lib/lua/lsqlite.so=pack/lsqlite.so \
    share/doc/lsqlite/LICENSE=LICENSE
rm -rf pack
if [ -n "$KEY" ]; then
    echo "sqlite3.lapp, lsqlite.lapp: signed with $KEY"
else
    echo "sqlite3.lapp, lsqlite.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
fi

# ---- install: into the devkit --------------------------------------------
if [ "$MODE" = install ]; then
    mkdir -p "$DK/include" "$DK/lib/pkgconfig"
    cp "$DIST/include/sqlite3.h" "$DIST/include/sqlite3ext.h" "$DK/include/"
    cp "$DIST/lib/libsqlite3.a" "$DK/lib/"
    cp "$DIST/lib/pkgconfig/sqlite3.pc" "$DK/lib/pkgconfig/"
    echo "installed: include/sqlite3.h, include/sqlite3ext.h, lib/libsqlite3.a, lib/pkgconfig/sqlite3.pc"
fi
echo "dist/include, dist/lib/libsqlite3.a, sqlite3.lapp, lsqlite.lapp: done"
