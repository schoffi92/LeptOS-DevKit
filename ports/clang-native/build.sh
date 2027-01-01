#!/bin/sh
# build.sh - clang and lld that run on LeptOS, as a pack (clang.lapp):
# /apps/clang/bin/clang, clang++, ld.lld, llvm-ar and more, with libc++.
#
#   ./build.sh            fetch, patch, build: clang.lapp (half an hour or more)
#   ./build.sh clean      remove what it made here (not in WORK)
#
# Needs ports/clang built, with its WORK (some 5 GB more go there), and what
# that needs, and rsync: run it on Linux or in WSL. The pack is signed with $PACK_KEY
# (default ~/.config/leptos/pack.key) if that exists (docs/pack_keys.md).
# JOBS (default: every CPU) limits the compile jobs.
set -e

VERSION=23.1.8
SHA256=3c29e3e3f31b01df916fabbbf3590bb1901e6e88f96daa1891f9722a33916433
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
WORK=${WORK:-$HERE/../clang/work}
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}
JOBS=${JOBS:-$(nproc)}
MAJOR=${VERSION%%.*}

if [ "$1" = clean ]; then
    rm -rf "$HERE/build" "$HERE/clang.lapp"
    exit 0
fi
HOSTBIN=$WORK/build-clang/bin
need_port clang clang/leptos/lib/libc++.a runtimes
[ -x "$HOSTBIN/clang-tblgen" ] || {
    echo "build.sh: build ports/clang first (WORK: $WORK)" >&2; exit 1; }
CMAKE=cmake
[ ! -x "$WORK"/cmake-*/bin/cmake ] || CMAKE=$(ls "$WORK"/cmake-*/bin/cmake)
N=$WORK/native
mkdir -p "$N" "$HERE/build"

# ---- Source ------------------------------------------------------------
# From the same archive as ports/clang's; in a folder of its own, as the patch
# is for the tools and that one's for libc++.
SRC=$N/llvm-project-$VERSION.src
PATCH=$(sha256sum < "$HERE/leptos.patch" | cut -c1-16)
if [ "$(cat "$SRC/.patched" 2>/dev/null)" != "$PATCH" ]; then
    if ! echo "$SHA256  $N/llvm.tar.xz" | sha256sum -c --status 2>/dev/null; then
        echo "fetching llvm-project $VERSION"
        curl -fsSL -o "$N/llvm.tar.xz" "https://github.com/llvm/llvm-project/releases/download/llvmorg-$VERSION/llvm-project-$VERSION.src.tar.xz"
        echo "$SHA256  $N/llvm.tar.xz" | sha256sum -c --quiet
    fi
    rm -rf "$N/new"; mkdir "$N/new"
    d=llvm-project-$VERSION.src
    tar -xJf "$N/llvm.tar.xz" -C "$N/new" --exclude='*/test' --exclude='*/unittests' --exclude='*/benchmarks' \
        "$d/llvm" "$d/clang" "$d/lld" "$d/cmake" "$d/third-party" "$d/libc" "$d/libunwind/include" "$d/compiler-rt/lib/builtins" "$d/compiler-rt/LICENSE.TXT"
    (cd "$N/new/$d" && git init -q && git apply "$HERE/leptos.patch" && rm -rf .git)
    for f in llvm clang lld; do     # left out above, and some CMakeLists name them anyway
        for t in test unittests benchmarks; do
            [ -e "$N/new/$d/$f/$t" ] || { mkdir -p "$N/new/$d/$f/$t"; : > "$N/new/$d/$f/$t/CMakeLists.txt"; }
        done
    done
    # Only what differs, so that another patch does not compile it all again.
    rsync -rlpc --delete --exclude=/.patched "$N/new/$d/" "$SRC/"
    rm -rf "$N/new"
    echo "$PATCH" > "$SRC/.patched"
fi

# ---- LLVM --------------------------------------------------------------
# The devkit on a fast disk: every compile reads its headers.
rm -rf "$N/dk" "$N/pack"
mkdir -p "$N/dk" "$N/pack/bin" "$N/pack/lib/leptos" "$N/pack/lib/clang" "$N/pack/share/doc/clang"
(cd "$DK" && tar -cf - bin include cmake clang lib/pkgconfig lib/*.so* $(ls lib/*.a lib/*.o 2>/dev/null)) | tar -xf - -C "$N/dk"
cat > "$N/toolchain.cmake" <<X
include("$N/dk/cmake/leptos.cmake")
set(CMAKE_C_COMPILER "$N/dk/bin/leptos-clang")
set(CMAKE_CXX_COMPILER "$N/dk/bin/leptos-clang++")
set(CMAKE_ASM_COMPILER "$N/dk/bin/leptos-clang++")
set(CMAKE_AR "$N/dk/clang/bin/llvm-ar")
set(CMAKE_RANLIB "$N/dk/clang/bin/llvm-ranlib")
X
B=$N/build
fresh clang-native "$B"
log() {
    l=$HERE/build/$1.log; shift
    "$@" > "$l" 2>&1 || { grep -a 'error:\|undefined' "$l" | head -20 >&2; tail -5 "$l" >&2; exit 1; }
}
# One program for all of the tools (LLVM_TOOL_LLVM_DRIVER_BUILD); without
# threads, as there is one CPU; and without what LeptOS has no use for.
log cmake "$CMAKE" -S "$SRC/llvm" -B "$B" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$N/toolchain.cmake" -DUNIX=1 \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/apps/clang \
    -DCMAKE_C_FLAGS="-ffile-prefix-map=$SRC/=" -DCMAKE_CXX_FLAGS="-std=gnu++17 -ffile-prefix-map=$SRC/=" \
    -DLLVM_ENABLE_PROJECTS="clang;lld" -DLLVM_TARGETS_TO_BUILD=X86 \
    -DLLVM_DEFAULT_TARGET_TRIPLE=x86_64-unknown-leptos -DLLVM_HOST_TRIPLE=x86_64-unknown-leptos \
    -DLLVM_NATIVE_TOOL_DIR="$HOSTBIN" -DLLVM_TABLEGEN="$HOSTBIN/llvm-tblgen" -DCLANG_TABLEGEN="$HOSTBIN/clang-tblgen" \
    -DLLVM_TOOL_LLVM_DRIVER_BUILD=ON -DLLVM_ENABLE_THREADS=OFF -DLLVM_ENABLE_PIC=OFF \
    -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON -DLLVM_ENABLE_ASSERTIONS=OFF -DLLVM_APPEND_VC_REV=OFF \
    -DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_BENCHMARKS=OFF -DLLVM_INCLUDE_EXAMPLES=OFF -DLLVM_INCLUDE_DOCS=OFF \
    -DCLANG_INCLUDE_TESTS=OFF -DCLANG_INCLUDE_DOCS=OFF \
    -DCLANG_ENABLE_STATIC_ANALYZER=OFF -DCLANG_PLUGIN_SUPPORT=OFF -DLLVM_ENABLE_PLUGINS=OFF -DLLVM_ENABLE_BINDINGS=OFF \
    -DLLVM_ENABLE_LIBXML2=OFF -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_ZLIB=FORCE_ON \
    -DZLIB_INCLUDE_DIR="$N/dk/include" -DZLIB_LIBRARY="$N/dk/lib/libz.so" \
    -DLLVM_ENABLE_LIBEDIT=OFF -DLLVM_ENABLE_LIBPFM=OFF -DLLVM_ENABLE_CURL=OFF -DLLVM_ENABLE_HTTPLIB=OFF \
    -DLLVM_ENABLE_BACKTRACES=OFF -DLLVM_ENABLE_CRASH_OVERRIDES=OFF -DLLVM_ENABLE_UNWIND_TABLES=OFF \
    -DLLVM_TOOL_CLANG_SHLIB_BUILD=OFF -DLLVM_TOOL_LIBCLANG_BUILD=OFF -DCLANG_RESOURCE_DIR=
log build "$CMAKE" --build "$B" --target llvm-driver clang-resource-headers -- -j"$JOBS"

# ---- The pack ----------------------------------------------------------
P=$N/pack
CC=$N/dk/bin/leptos-clang
strip -R .comment -o "$P/bin/llvm" "$B/bin/llvm"
"$CC" -O2 -Wall -o "$N/launcher" "$HERE/launcher.c"
strip -R .comment "$N/launcher"
for t in clang clang++ ld.lld llvm-ar llvm-ranlib llvm-nm llvm-objcopy llvm-strip llvm-objdump \
        llvm-readobj llvm-readelf llvm-size llvm-symbolizer llvm-addr2line llvm-cxxfilt; do
    cp "$N/launcher" "$P/bin/$t"
done

# What gcc's libgcc.a is to the devkit's own compilers.
mkdir -p "$N/rt"; rm -f "$N"/rt/*
R=$SRC/compiler-rt/lib/builtins
for f in "$R"/*.c "$R"/x86_64/*.c "$R"/x86_64/*.S; do
    b=$(basename "$f")
    case $b in      # for other systems, or what LeptOS has no use for
    atomic*|apple_*|os_version_check.c|gcc_personality_v0.c|clear_cache.c|enable_execute_stack.c|emutls.c|eprintf.c|trampoline_setup.c|chkstk*|*bf*|cpu_model*|crt*) continue ;;
    esac
    [ "$(dirname "$f")" = "$R" ] && { [ -e "$R/x86_64/$b" ] || [ -e "$R/x86_64/${b%.c}.S" ]; } && continue
    case $f in *.S) x="-x assembler-with-cpp" ;; *) x="-std=c11" ;; esac
    "$N/dk/clang/bin/clang" --target=x86_64-unknown-none-elf $x -O2 -fno-builtin -ffreestanding -fomit-frame-pointer \
        -fvisibility=hidden -fno-ident -ffile-prefix-map="$SRC/=" -I"$R" -I"$N/dk/include" -c "$f" -o "$N/rt/$b.o" 2>> "$HERE/build/builtins.log" \
        || echo "$b" >> "$HERE/build/builtins-left-out"
done
"$N/dk/clang/bin/llvm-ar" rcs "$P/lib/leptos/libclang_rt.builtins.a" "$N"/rt/*.o
cp "$DK"/clang/leptos/lib/libc++.a "$DK"/clang/leptos/lib/libc++abi.a "$DK"/clang/leptos/lib/libunwind.a "$P/lib/leptos/"
# libc.so has what these would: for -lm and the like.
for l in m pthread dl rt SDL2main; do "$N/dk/clang/bin/llvm-ar" rcs "$P/lib/leptos/lib$l.a"; done

# Some 2000 headers: one archive, which clang unpacks on its first run.
H=$N/headers
rm -rf "$H"; mkdir "$H"
cp -r "$B/lib/clang/$MAJOR/include" "$H/include" 2>/dev/null || cp -r "$B/tools/clang/lib/Headers" "$H/include"
rm -rf "$H/include"/ppc_wrappers "$H/include"/hlsl "$H/include"/openmp_wrappers "$H/include"/cuda_wrappers "$H/include"/llvm_libc_wrappers \
    "$H/include"/arm_* "$H/include"/riscv_* "$H/include"/CMakeFiles
python3 "$HERE/mkheaders.py" "$P/lib/clang/$MAJOR.tar.gz" include="$H/include" c++/v1="$DK/clang/leptos/include/c++/v1" > "$P/lib/clang/$MAJOR.id"
cp "$HERE/LICENSE" "$P/share/doc/clang/"

rm -rf "$HERE/build/pack"; cp -r "$P" "$HERE/build/pack"
(cd "$P" && find . -type f | sed 's|^\./||' | LC_ALL=C sort) > "$N/list"
set --
while read -r f; do set -- "$@" "$f=$P/$f"; done < "$N/list"
if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
cd "$HERE"
PACK_KEY=$KEY "$DK/bin/mkpack" clang.lapp manifest.json "$@"
if [ -n "$KEY" ]; then echo "clang.lapp: signed with $KEY"
else echo "clang.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
fi
