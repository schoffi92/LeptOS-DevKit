#!/bin/bash
# build.sh - Rust for LeptOS: Rust 1.101.0 with the target x86_64-unknown-leptos
# added, as a toolchain on this machine that cross-compiles for LeptOS. Programs
# are built with ./leptos-cargo, and link with LeptOS's libc.so.2.
#
#   ./build.sh            fetch, patch, x.py build: dist/ (rustc, cargo, std)
#   ./build.sh clean      remove what it made
#
# WORK=folder: where to unpack and build (default work/ here). It takes about
# 8 GB; in WSL a folder on Linux's own file system is much faster.
#
# rustc is built, LLVM is not (it is the Rust project's own build, fetched by
# x.py, as is the Rust that builds this one). Needs curl, git, tar, xz, python3,
# gcc and g++: run it on Linux (x86-64) or in WSL.
set -e

VERSION=1.101.0
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
WORK=${WORK:-$HERE/work}
SRC=$WORK/src
DIST=$HERE/dist
HOST=x86_64-unknown-linux-gnu
TARGET=x86_64-unknown-leptos
LIBC=library/vendor/libc-0.2.191

if [ "$1" = clean ]; then
    rm -rf "$HERE/work" "$DIST"
    [ "$WORK" = "$HERE/work" ] || echo "build.sh: $WORK is left: remove it yourself"
    exit 0
fi
mkdir -p "$WORK"

# The libc crate's types are written down in files/libc: do they still fit
# the devkit's headers?
python3 "$HERE/mkdefs.py" layout | cmp -s - "$HERE/test/checks/src/layout.rs" || {
    echo "build.sh: LeptOS's types have changed since files/libc was made: see mkdefs.py" >&2; exit 1; }

# ---- Source ----------------------------------------------------------------
release() {     # a file of the Rust release, and its SHA-256
    [ -f "$WORK/$1.ok" ] && return
    fetch "https://static.rust-lang.org/dist/$1" "$2" "$WORK/$1"
    touch "$WORK/$1.ok"
}
release "rustc-$VERSION-src.tar.xz" cbf1722005834f9a35d2154c8030a20a948da03c5299d6aa33dbca82ea43a04a
release "cargo-$VERSION-$HOST.tar.xz" 3e345d27736d3fd84da125f6d9023c493bceaa3a8a6d5007cb3988a28fbca20e
# The baseline is kept outside the source (src.git): with a .git inside, x.py
# takes it for a checkout of Rust's own repository.
G="git --git-dir=$SRC.git --work-tree=$SRC"
if [ ! -f "$SRC.git/unpacked" ]; then
    rm -rf "$SRC" "$SRC.git"
    mkdir -p "$SRC"
    tar -xJf "$WORK/rustc-$VERSION-src.tar.xz" -C "$SRC" --strip-components=1
    git --git-dir="$SRC.git" init -q
    $G config core.bare false
    $G config core.autocrlf false
    (cd "$SRC" && $G add -f compiler/rustc_target library/std library/unwind library/backtrace \
        "$LIBC" src/llvm-project/libunwind)
    $G -c user.name=build -c user.email=build@localhost commit -q -m pristine
    touch "$SRC.git/unpacked"
fi
cd "$SRC"
if git apply --check "$HERE/leptos.patch" 2>/dev/null; then
    git apply "$HERE/leptos.patch"
elif ! git apply --reverse --check "$HERE/leptos.patch" 2>/dev/null; then
    echo "build.sh: leptos.patch applies neither way to $SRC: is it $VERSION?" >&2
    exit 1
fi                                      # (else: already applied)
# The new files; unchanged ones keep their dates, so nothing is built twice.
newfiles() { (cd "$1" && find . -type f) | while read -r f; do
    cmp -s "$1/$f" "$2/$f" || install -D -m 644 "$1/$f" "$2/$f"; done; }
newfiles "$HERE/files/compiler" compiler
newfiles "$HERE/files/library" library
newfiles "$HERE/files/libc" "$LIBC"
# Cargo checks vendored files by this list: without one it takes them as they are.
python3 -I - "$LIBC/.cargo-checksum.json" <<'PY'
import json, sys
j = json.load(open(sys.argv[1]))
if j["files"]:
    j["files"] = {}
    json.dump(j, open(sys.argv[1], "w"))
PY
# The source has the crate twice, and x.py builds std with the other one.
diff -rq "$LIBC" "${LIBC#library/}" > /dev/null || {
    rm -rf "${LIBC#library/}"
    cp -r "$LIBC" "${LIBC#library/}"
}

# ---- libunwind -------------------------------------------------------------
# std's unwinder, from Rust's own copy of LLVM: position-independent, for
# cdylibs too (the devkit's is not).
U=$SRC/src/llvm-project/libunwind
UW=$WORK/unwind
mkdir -p "$UW"
F="-m64 -O2 -fPIC -fno-stack-protector -fstrict-aliasing -funwind-tables -ffunction-sections \
 -fdata-sections -fvisibility=hidden -nostdinc -U_FORTIFY_SOURCE -D__LeptOS__ \
 -D_POSIX_TIMERS=200809L -D_POSIX_MONOTONIC_CLOCK=200809L -DNDEBUG \
 -D_LIBUNWIND_DISABLE_VISIBILITY_ANNOTATIONS -D_LIBUNWIND_IS_NATIVE_ONLY -I$U/include \
 -isystem $DK/include/leptos -isystem $DK/include -isystem $(gcc -print-file-name=include)"
objs=
for f in Unwind-sjlj.c UnwindLevel1-gcc-ext.c UnwindLevel1.c UnwindRegistersRestore.S \
         UnwindRegistersSave.S libunwind.cpp; do
    o=$UW/${f%.*}.o
    case $f in
        # shellcheck disable=SC2086
        *.cpp) g++ $F -nostdinc++ -std=c++17 -fno-exceptions -fno-rtti -c "$U/src/$f" -o "$o" ;;
        *.c) gcc $F -std=gnu11 -fexceptions -c "$U/src/$f" -o "$o" ;;
        *) gcc $F -c "$U/src/$f" -o "$o" ;;
    esac
    objs="$objs $o"
done
rm -f "$UW/new.a"
# shellcheck disable=SC2086
ar rcsD "$UW/new.a" $objs
if ! cmp -s "$UW/new.a" "$UW/libunwind.a"; then
    mv "$UW/new.a" "$UW/libunwind.a"
    touch library/unwind/src/lib.rs     # which holds it
fi

# ---- Build -----------------------------------------------------------------
sed "s#@DEVKIT@#$DK#; s#@UNWIND@#$UW#" "$HERE/files/bootstrap.toml" > "$WORK/bootstrap.toml"
cmp -s "$WORK/bootstrap.toml" bootstrap.toml || cp "$WORK/bootstrap.toml" bootstrap.toml
# (The Rust that builds this one does not know the target yet: that is fine.)
BOOTSTRAP_SKIP_TARGET_SANITY=1 python3 x.py build --stage 1 library --target "$HOST,$TARGET"

# ---- dist/ -----------------------------------------------------------------
rm -rf "$DIST"
mkdir -p "$DIST/bin" "$DIST/lib/rustlib"
S1=$SRC/build/$HOST/stage1
cp "$S1/bin/rustc" "$DIST/bin/"
find "$S1/lib" -maxdepth 1 -name '*.so*' -exec cp -P {} "$DIST/lib/" \;
cp -r "$S1/lib/rustlib/$HOST" "$S1/lib/rustlib/$TARGET" "$DIST/lib/rustlib/"
SC=$DIST/lib/rustlib/$TARGET/lib/self-contained
mkdir -p "$SC"
cp "$DK/lib/crt1.o" "$DK/lib/libc.so" "$SC/"
# cargo is the release's own; the libc crate is for programs that use it.
tar -xJf "$WORK/cargo-$VERSION-$HOST.tar.xz" -C "$DIST/bin" --strip-components=3 \
    "cargo-$VERSION-$HOST/cargo/bin/cargo"
cp -r "$LIBC" "$DIST/libc"
"$DIST/bin/rustc" --print target-list | grep -x "$TARGET" > /dev/null
port_made rust
echo "build.sh: $HERE/leptos-cargo is cargo for LeptOS ($TARGET)"
