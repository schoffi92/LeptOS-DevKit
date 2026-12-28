#!/bin/sh
# build-leptos.sh - sqlite3.lapp, built on LeptOS itself (build.sh is for
# Linux and WSL, and makes the library for the devkit too). Run by LeptOS's
# devkit, with SQLite's source unpacked in upstream/ (ports/README.md). The
# options are build.sh's, which says what they are for: change both together.
set -e
FLAGS="-O2 -w -DSQLITE_THREADSAFE=1 -DSQLITE_MAX_MMAP_SIZE=0 -DHAVE_MREMAP=0 \
 -DHAVE_USLEEP=1 -DHAVE_LOCALTIME_R=1 -DHAVE_GMTIME_R=1 \
 -DSQLITE_ENABLE_FTS5 -DSQLITE_ENABLE_RTREE -DSQLITE_ENABLE_GEOPOLY \
 -DSQLITE_ENABLE_MATH_FUNCTIONS -DSQLITE_ENABLE_DBSTAT_VTAB \
 -DSQLITE_ENABLE_COLUMN_METADATA -DSQLITE_ENABLE_STAT4 \
 -Dfchmod=sqlite_leptos_fchmod -Dfchown=sqlite_leptos_fchown \
 -Dgethostname=sqlite_leptos_gethostname"
rm -rf build pack sqlite3.lapp
mkdir -p build pack
leptos-cc $FLAGS -c upstream/sqlite3.c -o build/sqlite3.o
leptos-cc $FLAGS -c upstream/shell.c -o build/shell.o
leptos-cc -O2 -c leptos.c -o build/leptos.o
echo 'const unsigned long posix_stack_size = 1024 * 1024;' > build/stack.c
leptos-cc -O2 -c build/stack.c -o build/stack.o
leptos-cc -o build/sqlite3 build/shell.o build/sqlite3.o build/leptos.o build/stack.o -lm

strip -o pack/sqlite3 build/sqlite3
mkpack sqlite3.lapp manifest.json bin/sqlite3=pack/sqlite3 share/doc/sqlite3/LICENSE=LICENSE
rm -rf pack
