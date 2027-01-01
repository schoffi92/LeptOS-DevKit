#!/bin/sh
# build.sh - clang for the devkit: LLVM's clang and lld, built from source
# for this machine, and LLVM's libc++ (with libc++abi and libunwind) built
# with that clang for LeptOS. Installed in the devkit's clang/ folder, for
# bin/leptos-clang and bin/leptos-clang++ (docs/cpp.md):
#
#   clang/bin            clang, clang++, ld.lld, llvm-ar, llvm-nm, ... (this machine's)
#   clang/lib/clang/N    clang's own headers (stddef.h, the intrinsics, ...)
#   clang/leptos         libc++ for LeptOS: include/c++/v1, lib/libc++.a,
#                        lib/libc++abi.a, lib/libunwind.a
#
#   ./build.sh            fetch, build, install (an hour or so, the first time)
#   ./build.sh clang      only clang and lld (stage 1)
#   ./build.sh runtimes   only libc++ (stage 2), with the clang already installed
#   ./build.sh clean      remove the sources and builds (not what it installed)
#
# Needs a C++17 compiler (g++ 7.4 or later), ninja, python3, curl, xz. A
# CMake new enough for LLVM (3.20) is fetched if this machine's is older.
# WORK (default: ports/clang/work) holds the sources and builds, some 15
# GB: on WSL, a folder in Linux's own file system (WORK=~/leptos-clang)
# builds several times faster than one under /mnt. JOBS (default: every
# CPU) limits the compile jobs; links are two at a time. On WSL, if
# Windows runs short of memory, JOBS=6.
set -e

VERSION=23.1.8
CMAKE_VERSION=3.31.8
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
WORK=${WORK:-$HERE/work}
SRC=$WORK/llvm-project-$VERSION.src
PREFIX=$DK/clang
JOBS=${JOBS:-$(nproc)}
URL=https://github.com/llvm/llvm-project/releases/download/llvmorg-$VERSION

if [ "$1" = clean ]; then
    rm -rf "$WORK"
    exit 0
fi
mkdir -p "$WORK"

# ---- CMake ---------------------------------------------------------------
CMAKE=cmake
cmake_ok() {
    v=$("$1" --version 2>/dev/null | sed -n 's/^cmake version \([0-9]*\)\.\([0-9]*\).*/\1 \2/p')
    [ -n "$v" ] && set -- $v && { [ "$1" -gt 3 ] || { [ "$1" -eq 3 ] && [ "$2" -ge 20 ]; }; }
}
if ! cmake_ok cmake; then
    CMAKE=$WORK/cmake-$CMAKE_VERSION-linux-x86_64/bin/cmake
    if ! cmake_ok "$CMAKE"; then
        echo "fetching CMake $CMAKE_VERSION (this machine's is older than 3.20)"
        fetch_tar "https://github.com/Kitware/CMake/releases/download/v$CMAKE_VERSION/cmake-$CMAKE_VERSION-linux-x86_64.tar.gz" \
            630615d8e98ac33eba7fbe472626dff5c899c85af3c024585ae109166a6909d0 "$WORK"
    fi
fi

# ---- Sources ---------------------------------------------------------------
# What is built of the project: LLVM, clang, lld, and the C++ runtimes (and
# the LLVM libc headers libc++ shares). Its tests are left out.
if [ ! -f "$SRC/.fetched" ]; then
    rm -rf "$SRC"
    echo "fetching llvm-project $VERSION"
    fetch_tar "$URL/llvm-project-$VERSION.src.tar.xz" \
        3c29e3e3f31b01df916fabbbf3590bb1901e6e88f96daa1891f9722a33916433 "$WORK" \
        --exclude='*/test' --exclude='*/unittests' --exclude='*/benchmarks' \
        "llvm-project-$VERSION.src/llvm" "llvm-project-$VERSION.src/clang" \
        "llvm-project-$VERSION.src/lld" "llvm-project-$VERSION.src/cmake" \
        "llvm-project-$VERSION.src/third-party" "llvm-project-$VERSION.src/runtimes" \
        "llvm-project-$VERSION.src/libcxx" "llvm-project-$VERSION.src/libcxxabi" \
        "llvm-project-$VERSION.src/libunwind" "llvm-project-$VERSION.src/libc"
    for d in llvm clang lld libcxx libcxxabi libunwind; do
        # left out above, and some CMakeLists name them anyway
        for t in test unittests benchmarks; do
            [ -e "$SRC/$d/$t" ] || { mkdir -p "$SRC/$d/$t"; : > "$SRC/$d/$t/CMakeLists.txt"; }
        done
    done
    ( cd "$SRC" && git init -q && git add -A && \
      git -c user.name=build -c user.email=build@localhost commit -qm "llvm-project $VERSION" )
    touch "$SRC/.fetched"
fi
cd "$SRC"
# A folder that is not its own repository would be taken as a folder of
# the devkit's, and git apply would skip every path in it, saying nothing.
[ "$(git rev-parse --show-toplevel 2>/dev/null)" = "$(pwd -P)" ] || {
    echo "build.sh: $SRC is not a git repository: ./build.sh clean, then again" >&2; exit 1; }
if [ ! -s "$HERE/leptos.patch" ]; then
    :
elif git apply --check "$HERE/leptos.patch" 2>/dev/null; then
    git apply "$HERE/leptos.patch"
elif ! git apply --reverse --check "$HERE/leptos.patch" 2>/dev/null; then
    echo "build.sh: leptos.patch does not apply" >&2; exit 1
fi

# ---- Stage 1: clang and lld, for this machine --------------------------------
# (gold opens every object of a big link at once: more than 1024.)
ulimit -n "$(ulimit -Hn)" 2>/dev/null || ulimit -n 8192 2>/dev/null || true
if [ "$1" != runtimes ]; then
    "$CMAKE" -S "$SRC/llvm" -B "$WORK/build-clang" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$PREFIX" \
        -DLLVM_ENABLE_PROJECTS="clang;lld" \
        -DLLVM_TARGETS_TO_BUILD=X86 \
        -DLLVM_ENABLE_ASSERTIONS=OFF -DLLVM_APPEND_VC_REV=OFF \
        -DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_BENCHMARKS=OFF \
        -DLLVM_INCLUDE_EXAMPLES=OFF -DLLVM_INCLUDE_DOCS=OFF \
        -DCLANG_INCLUDE_TESTS=OFF -DCLANG_INCLUDE_DOCS=OFF \
        -DCLANG_ENABLE_STATIC_ANALYZER=OFF \
        -DLLVM_ENABLE_LIBXML2=OFF -DLLVM_ENABLE_ZSTD=OFF \
        -DLLVM_ENABLE_BINDINGS=OFF \
        -DLLVM_INSTALL_TOOLCHAIN_ONLY=ON \
        -DLLVM_DISTRIBUTION_COMPONENTS="clang;clang-resource-headers;lld;llvm-ar;llvm-ranlib;llvm-nm;llvm-objcopy;llvm-strip;llvm-objdump;llvm-readobj;llvm-size;llvm-symbolizer;llvm-cxxfilt" \
        -DLLVM_TOOL_CLANG_SHLIB_BUILD=OFF -DLLVM_TOOL_LIBCLANG_BUILD=OFF \
        -DLLVM_STATIC_LINK_CXX_STDLIB=ON \
        -DLLVM_PARALLEL_COMPILE_JOBS="$JOBS" -DLLVM_PARALLEL_LINK_JOBS=2 \
        $(command -v ld.gold >/dev/null && echo -DLLVM_USE_LINKER=gold)
    # Only what is installed (LLVM_DISTRIBUTION_COMPONENTS), not every tool.
    "$CMAKE" --build "$WORK/build-clang" --target distribution -- -j"$JOBS"
    rm -rf "$PREFIX"
    "$CMAKE" --build "$WORK/build-clang" --target install-distribution-stripped >/dev/null
    for alias in readelf:readobj addr2line:symbolizer; do   # the same programs, by other names
        [ -e "$PREFIX/bin/llvm-${alias%%:*}" ] || ln -s "llvm-${alias#*:}" "$PREFIX/bin/llvm-${alias%%:*}"
    done
    echo "clang $VERSION installed: $PREFIX"
fi
[ "$1" = clang ] && exit 0
[ -x "$PREFIX/bin/clang++" ] || { echo "build.sh: no $PREFIX/bin/clang++: ./build.sh first" >&2; exit 1; }

# ---- Stage 2: libc++, libc++abi, libunwind, for LeptOS -----------------------
# With leptos-clang++ (the devkit's flags, LeptOS's headers); CMake's checks
# make libraries, not programs, as there is no libc++ to link yet.
B=$WORK/build-runtimes
rm -rf "$B"
mkdir -p "$B"
cat > "$B/toolchain.cmake" <<TOOLCHAIN
include("$DK/cmake/leptos.cmake")
set(CMAKE_C_COMPILER "$DK/bin/leptos-clang")
set(CMAKE_CXX_COMPILER "$DK/bin/leptos-clang++")
set(CMAKE_ASM_COMPILER "$DK/bin/leptos-clang++")   # (leptos-cc takes .c only)
set(CMAKE_AR "$PREFIX/bin/llvm-ar")
set(CMAKE_RANLIB "$PREFIX/bin/llvm-ranlib")
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
TOOLCHAIN
STAGE=$B/stage
# These libraries go into programs: not with the folder they were built in.
MAP="-ffile-prefix-map=$SRC/= -fno-ident"
"$CMAKE" -S "$SRC/runtimes" -B "$B" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$B/toolchain.cmake" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$STAGE" \
    -DCMAKE_C_FLAGS="$MAP" -DCMAKE_CXX_FLAGS="$MAP" -DCMAKE_ASM_FLAGS="$MAP" \
    -DLLVM_ENABLE_RUNTIMES="libcxx;libcxxabi;libunwind" \
    -DRUNTIMES_USE_LIBC=newlib \
    -DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_DOCS=OFF \
    -DLIBCXX_ENABLE_SHARED=OFF -DLIBCXX_ENABLE_STATIC=ON \
    -DLIBCXX_CXX_ABI=libcxxabi \
    -DLIBCXX_HAS_PTHREAD_API=ON -DLIBCXX_HAS_MUSL_LIBC=OFF \
    -DLIBCXX_ENABLE_FILESYSTEM=ON -DLIBCXX_ENABLE_LOCALIZATION=ON \
    -DLIBCXX_ENABLE_TIME_ZONE_DATABASE=OFF \
    -DLIBCXX_INCLUDE_TESTS=OFF -DLIBCXX_INCLUDE_BENCHMARKS=OFF \
    -DLIBCXX_ENABLE_STATIC_ABI_LIBRARY=OFF \
    -DLIBCXX_HARDENING_MODE=none \
    -DLIBCXXABI_ENABLE_SHARED=OFF -DLIBCXXABI_ENABLE_STATIC=ON \
    -DLIBCXXABI_USE_LLVM_UNWINDER=ON -DLIBCXXABI_ENABLE_STATIC_UNWINDER=OFF \
    -DLIBCXXABI_HAS_PTHREAD_API=ON -DLIBCXXABI_INCLUDE_TESTS=OFF \
    -DLIBCXXABI_HAS_CXA_THREAD_ATEXIT_IMPL=OFF \
    -DLIBUNWIND_ENABLE_SHARED=OFF -DLIBUNWIND_ENABLE_STATIC=ON \
    -DLIBUNWIND_USE_COMPILER_RT=OFF -DLIBUNWIND_INCLUDE_TESTS=OFF \
    -DLIBUNWIND_ENABLE_THREADS=ON
"$CMAKE" --build "$B" -- -j"$JOBS"

# What gcc's crtbegin.o and a fuller libc would give: into libc++abi.a (as
# in ports/libcxx).
for f in dso_handle posix_memalign; do
    "$DK/bin/leptos-clang" -O2 $MAP -c "$DK/ports/libcxx/support/$f.c" -o "$B/$f.o"
done

"$CMAKE" --install "$B" >/dev/null
"$PREFIX/bin/llvm-ar" rcs "$STAGE/lib/libc++abi.a" "$B/dso_handle.o" "$B/posix_memalign.o"
rm -rf "$PREFIX/leptos"
mkdir -p "$PREFIX/leptos/include/c++" "$PREFIX/leptos/lib"
cp -R "$STAGE/include/c++/v1" "$PREFIX/leptos/include/c++/v1"
cp "$STAGE/lib/libc++.a" "$STAGE/lib/libc++abi.a" "$STAGE/lib/libunwind.a" "$PREFIX/leptos/lib/"
# Destructors of thread_local objects (CMake leaves them out: LeptOS is not UNIX
# to it). With the headers just installed.
"$DK/bin/leptos-clang++" -std=c++23 -O2 $MAP -D_LIBCXXABI_BUILDING_LIBRARY \
    -I"$SRC/libcxxabi/include" -I"$SRC/libcxxabi/src" \
    -c "$SRC/libcxxabi/src/cxa_thread_atexit.cpp" -o "$B/cxa_thread_atexit.o"
"$PREFIX/bin/llvm-ar" rcs "$PREFIX/leptos/lib/libc++abi.a" "$B/cxa_thread_atexit.o"
port_made clang
echo "libc++ $VERSION for LeptOS installed: $PREFIX/leptos"
