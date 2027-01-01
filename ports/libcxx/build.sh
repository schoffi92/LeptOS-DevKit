#!/bin/sh
# build.sh - LLVM's libc++ 12 for LeptOS: libc++, libc++abi and libunwind as
# static libraries, built with this machine's g++ and the devkit's
# toolchain file, installed in the devkit (include/c++/v1, lib/libc++.a,
# lib/libc++abi.a, lib/libunwind.a) for bin/leptos-c++ (docs/cpp.md).
#
#   ./build.sh          fetch, patch, build, install
#   ./build.sh clean    remove what it made (not what it installed)
#
# Needs g++ 9 or later, cmake, ninja, curl. libc++ 12 is the last one that
# GCC 9 builds; with clang 17+ a newer one would do (VERSION, below).
set -e

VERSION=12.0.1
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
SRC=$HERE/upstream
BUILD=${BUILD:-$HERE/build}
URL=https://github.com/llvm/llvm-project/releases/download/llvmorg-$VERSION

if [ "$1" = clean ]; then
    rm -rf "$SRC" "$BUILD"
    exit 0
fi

# ---- Sources -----------------------------------------------------------
if [ ! -f "$SRC/.fetched-$VERSION" ]; then
    rm -rf "$SRC"
    mkdir -p "$SRC"
    for p in libcxx libcxxabi libunwind; do
        echo "fetching $p $VERSION"
        case $p in
            libcxx)    sum=a42089cd358f661823c490741f8be98701d983a7ee5152c8649075da681a9d15 ;;
            libcxxabi) sum=88efe8e391767a1e8f42b509879abe766c9f44b1781ad1900975ae6b516b91d0 ;;
            libunwind) sum=0bea6089518395ca65cf58b0a450716c5c99ce1f041079d3aa42d280ace15ca4 ;;
        esac
        fetch_tar "$URL/$p-$VERSION.src.tar.xz" $sum "$SRC" \
            --exclude="$p-$VERSION.src/test" --exclude="$p-$VERSION.src/benchmarks" \
            --exclude="$p-$VERSION.src/docs" --exclude="$p-$VERSION.src/utils/google-benchmark"
        mv "$SRC/$p-$VERSION.src" "$SRC/$p"
        mkdir -p "$SRC/$p/test"              # left out, but added unconditionally
        : > "$SRC/$p/test/CMakeLists.txt"
    done
    echo "fetching llvm $VERSION (its cmake folder only)"
    fetch_tar "$URL/llvm-$VERSION.src.tar.xz" \
        7d9a8405f557cefc5a21bf5672af73903b64749d9bc3a50322239f56f34ffddf "$SRC" "llvm-$VERSION.src/cmake"
    mv "$SRC/llvm-$VERSION.src" "$SRC/llvm"
    ( cd "$SRC" && git init -q && git add -A && \
      git -c user.name=build -c user.email=build@localhost commit -qm "libc++ $VERSION" )
    touch "$SRC/.fetched-$VERSION"
fi
cd "$SRC"
# A folder that is not its own repository would be taken as a folder of
# the devkit's, and git apply would skip every path in it, saying nothing.
[ "$(git rev-parse --show-toplevel 2>/dev/null)" = "$(pwd -P)" ] || {
    echo "build.sh: $SRC is not a git repository: ./build.sh clean, then again" >&2; exit 1; }
if git apply --check "$HERE/leptos.patch" 2>/dev/null; then
    git apply "$HERE/leptos.patch"
elif ! git apply --reverse --check "$HERE/leptos.patch" 2>/dev/null; then
    echo "build.sh: leptos.patch does not apply" >&2; exit 1
fi

# ---- Build -------------------------------------------------------------
# The devkit's toolchain, with leptos-c++ for C, C++ and assembler; CMake's
# checks make libraries, not programs, as there is no libc++ to link yet.
fresh libcxx "$BUILD"
cat > "$BUILD/toolchain.cmake" <<TOOLCHAIN
include("$DK/cmake/leptos.cmake")
set(CMAKE_C_COMPILER "$DK/bin/leptos-c++")
set(CMAKE_CXX_COMPILER "$DK/bin/leptos-c++")
set(CMAKE_ASM_COMPILER "$DK/bin/leptos-c++")
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
# Asserts name source files: not where they are on this machine.
add_compile_options("-ffile-prefix-map=$SRC/=")
TOOLCHAIN
TC="-DCMAKE_TOOLCHAIN_FILE=$BUILD/toolchain.cmake -DCMAKE_BUILD_TYPE=Release -G Ninja"
STAGE=$BUILD/stage

# libc++'s headers first: libc++abi is built with them.
cmake -S "$SRC/libcxx" -B "$BUILD/libcxx" $TC \
    -DCMAKE_INSTALL_PREFIX="$STAGE" \
    -DLIBCXX_ENABLE_SHARED=OFF -DLIBCXX_ENABLE_STATIC=ON \
    -DLIBCXX_CXX_ABI=libcxxabi -DLIBCXX_CXX_ABI_INCLUDE_PATHS="$SRC/libcxxabi/include" \
    -DLIBCXX_HAS_PTHREAD_API=ON -DLIBCXX_HAS_MUSL_LIBC=OFF \
    -DLIBCXX_ENABLE_FILESYSTEM=ON -DLIBCXX_ENABLE_EXPERIMENTAL_LIBRARY=OFF \
    -DLIBCXX_INCLUDE_TESTS=OFF -DLIBCXX_INCLUDE_BENCHMARKS=OFF -DLIBCXX_INCLUDE_DOCS=OFF \
    -DLIBCXX_ENABLE_STATIC_ABI_LIBRARY=OFF -DLIBCXX_STANDALONE_BUILD=ON
cmake --build "$BUILD/libcxx" --target generate-cxx-headers

cmake -S "$SRC/libunwind" -B "$BUILD/libunwind" $TC \
    -DCMAKE_INSTALL_PREFIX="$STAGE" \
    -DLIBUNWIND_ENABLE_SHARED=OFF -DLIBUNWIND_ENABLE_STATIC=ON \
    -DLIBUNWIND_USE_COMPILER_RT=OFF -DLIBUNWIND_INCLUDE_TESTS=OFF -DLIBUNWIND_INCLUDE_DOCS=OFF \
    -DLIBUNWIND_ENABLE_THREADS=ON
cmake --build "$BUILD/libunwind"

cmake -S "$SRC/libcxxabi" -B "$BUILD/libcxxabi" $TC \
    -DCMAKE_INSTALL_PREFIX="$STAGE" \
    -DLIBCXXABI_ENABLE_SHARED=OFF -DLIBCXXABI_ENABLE_STATIC=ON \
    -DLIBCXXABI_LIBCXX_PATH="$SRC/libcxx" \
    -DLIBCXXABI_LIBCXX_INCLUDES="$BUILD/libcxx/include/c++/v1" \
    -DLIBCXXABI_USE_LLVM_UNWINDER=ON -DLIBCXXABI_LIBUNWIND_PATH="$SRC/libunwind" \
    -DLIBCXXABI_ENABLE_STATIC_UNWINDER=OFF -DLIBCXXABI_HAS_PTHREAD_API=ON \
    -DLIBCXXABI_INCLUDE_TESTS=OFF -DLIBCXXABI_ENABLE_NEW_DELETE_DEFINITIONS=ON \
    -DLIBCXXABI_HAS_CXA_THREAD_ATEXIT_IMPL=OFF    # not in libc: libc++abi's own
cmake --build "$BUILD/libcxxabi"

cmake --build "$BUILD/libcxx"

# What gcc's crtbegin.o and a fuller libc would give: into libc++abi.a.
for f in dso_handle posix_memalign call_terminate; do
    "$DK/bin/leptos-cc" -O2 -c "$HERE/support/$f.c" -o "$BUILD/$f.o"
done

# ---- Install in the devkit ---------------------------------------------
rm -rf "$STAGE"
for p in libunwind libcxxabi libcxx; do cmake --install "$BUILD/$p" >/dev/null; done
rm -rf "$DK/include/c++"
mkdir -p "$DK/include/c++"
cp -R "$STAGE/include/c++/v1" "$DK/include/c++/v1"
ar rcs "$STAGE/lib/libc++abi.a" "$BUILD/dso_handle.o" "$BUILD/posix_memalign.o" "$BUILD/call_terminate.o"
cp "$STAGE/lib/libc++.a" "$STAGE/lib/libc++abi.a" "$STAGE/lib/libunwind.a" "$DK/lib/"
port_made libcxx
echo "libc++ $VERSION installed: $DK/include/c++/v1, $DK/lib/libc++.a, libc++abi.a, libunwind.a"
