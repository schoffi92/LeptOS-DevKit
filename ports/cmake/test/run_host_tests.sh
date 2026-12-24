#!/bin/sh
# run_host_tests.sh - CMake built for this machine (Linux or WSL) from the
# same patched source as the pack, with __LeptOS__ defined for the C++
# files, laid out as the pack is (bin/, share/cmake-3.31.tar.gz), and tried:
# the first-run unpacking, ctest and cpack, a C project built with the Unix
# Makefiles generator, cmake -E tar, Platform/LeptOS.cmake (README.md,
# "Tests").
#
#   ./run_host_tests.sh          build into $WORK, run the checks
#
# WORK (default: /tmp/leptos-cmake-tests) holds the build, some 2 GB.
# JOBS (default: every CPU) limits the compile jobs. The make used is
# ports/make/test/run_host_tests.sh's (patched, commands run with
# posix_spawn) if that has been run, else this machine's. Needs what build.sh needs.
set -e

VERSION=3.31.8
SERIES=3.31
HERE=$(cd "$(dirname "$0")" && pwd)
W=${WORK:-/tmp/leptos-cmake-tests}
JOBS=${JOBS:-$(nproc)}
SRC=$W/cmake-$VERSION
mkdir -p "$W"

# ---- Build ---------------------------------------------------------------
if [ ! -f "$SRC/.patched" ]; then
    rm -rf "$SRC"
    curl -fsSL "https://github.com/Kitware/CMake/releases/download/v$VERSION/cmake-$VERSION.tar.gz" \
        | tar -xz -C "$W"
    ( cd "$SRC" && patch -p1 -s < "$HERE/../leptos.patch" )
    touch "$SRC/.patched"
fi
if command -v ninja >/dev/null; then GEN=Ninja; else GEN="Unix Makefiles"; fi
cmake -S "$SRC" -B "$W/build" -G "$GEN" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_FLAGS=-D__LeptOS__ -DCMAKE_INSTALL_PREFIX=/apps/cmake \
    -DBUILD_TESTING=OFF -DBUILD_CursesDialog=OFF -DCMAKE_USE_OPENSSL=OFF >/dev/null
cmake --build "$W/build" -- -j"$JOBS" >/dev/null
rm -rf "$W/stage"
DESTDIR=$W/stage cmake --install "$W/build" >/dev/null

# ---- The pack's layout -------------------------------------------------------
T=$W/t
rm -rf "$T"
mkdir -p "$T/apps/cmake/bin" "$T/apps/cmake/share" "$T/home"
cp "$W/stage/apps/cmake/bin/cmake" "$W/stage/apps/cmake/bin/ctest" \
    "$W/stage/apps/cmake/bin/cpack" "$T/apps/cmake/bin/"
tar -czf "$T/apps/cmake/share/cmake-$SERIES.tar.gz" -C "$W/stage/apps/cmake/share/cmake-$SERIES" .
export HOME=$T/home
B=$T/apps/cmake/bin
C=$B/cmake

fails=0
check() {   # check NAME COMMAND...: PASS if the command succeeds
    name=$1; shift
    if "$@" >"$T/out" 2>&1; then echo "PASS $name"; else echo "FAIL $name"; sed 's/^/    /' "$T/out"; fails=$((fails + 1)); fi
}

check "first run unpacks" sh -c "'$C' --version 2>&1 | grep -q 'unpacking its modules'"
check "modules in ~/.cache" test -f "$HOME/.cache/cmake-$VERSION/Modules/CMake.cmake"
check "second run doesn't" sh -c "! '$C' --version 2>&1 | grep -q unpacking"
check "--help-command" sh -c "'$C' --help-command project | grep -q '^project'"
check "ctest runs" "$B/ctest" --version
check "cpack runs" "$B/cpack" --version

# ---- A C project ---------------------------------------------------------------
M=$(command -v make)
MK=/tmp/leptos-make-tests
if [ -x "$MK/src/make" ]; then
    M=$MK/src/make
    echo "make: $M (ports/make's, patched)"
else
    echo "make: $M (ports/make/test/run_host_tests.sh not run)"
fi
P=$T/proj
mkdir -p "$P/src" "$P/lib"
cat > "$P/CMakeLists.txt" <<'EOF'
cmake_minimum_required(VERSION 3.13)
project(hello C)
include(CheckFunctionExists)
check_function_exists(strdup HAVE_STRDUP)
configure_file(config.h.in config.h)
add_subdirectory(lib)
add_executable(hello src/main.c)
target_include_directories(hello PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(hello PRIVATE greet)
enable_testing()
add_test(NAME runs COMMAND hello)
set_tests_properties(runs PROPERTIES PASS_REGULAR_EXPRESSION "hello, world")
install(TARGETS hello DESTINATION bin)
set(CPACK_GENERATOR TGZ)
include(CPack)
EOF
cat > "$P/lib/CMakeLists.txt" <<'EOF'
add_library(greet STATIC greet.c)
target_include_directories(greet PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
EOF
echo '#cmakedefine HAVE_STRDUP 1' > "$P/config.h.in"
printf '#include <stdio.h>\nvoid greet(void) { puts("hello, world"); }\n' > "$P/lib/greet.c"
echo 'void greet(void);' > "$P/lib/greet.h"
printf '#include "config.h"\n#include "greet.h"\nint main(void) { greet(); return HAVE_STRDUP - 1; }\n' > "$P/src/main.c"
cd "$P"
check "configure" "$C" -S . -B build -G "Unix Makefiles" -DCMAKE_MAKE_PROGRAM="$M"
check "build -j4" "$C" --build build -j4
check "ctest passes" sh -c "cd build && '$B/ctest'"
check "cpack makes the package" sh -c "cd build && '$B/cpack' && ls hello-*.tar.gz"
check "cmake -E tar c" "$C" -E tar czf src.tgz src lib CMakeLists.txt
check "cmake -E tar t" sh -c "'$C' -E tar tzf src.tgz | grep -q '^lib/greet.c'"
sleep 1; touch CMakeLists.txt
check "reruns cmake" sh -c "'$M' -C build 2>&1 | grep -q 'Configuring done'"

# ---- Platform/LeptOS.cmake -------------------------------------------------------
P=$T/proj2
mkdir -p "$P"
cat > "$P/CMakeLists.txt" <<'EOF'
cmake_minimum_required(VERSION 3.13)
project(p C)
add_library(greet SHARED g.c)
set_target_properties(greet PROPERTIES VERSION 1.0 SOVERSION 1)
add_executable(app m.c)
target_link_libraries(app greet ${CMAKE_DL_LIBS})
set_target_properties(app PROPERTIES INSTALL_RPATH "$ORIGIN/../lib" BUILD_WITH_INSTALL_RPATH ON)
EOF
echo 'int g(void) { return 0; }' > "$P/g.c"
echo 'int g(void); int main(void) { return g(); }' > "$P/m.c"
cd "$P"
check "LeptOS platform: configure" sh -c "'$C' -S . -B b -DCMAKE_SYSTEM_NAME=LeptOS > cfg.log 2>&1"
check "LeptOS platform: not unknown" sh -c "! grep -q 'System is unknown' cfg.log"
check "LeptOS platform: build" "$C" --build b
check "LeptOS platform: SONAME" sh -c "readelf -d b/libgreet.so.1.0 | grep -q 'SONAME.*libgreet.so.1'"
check "LeptOS platform: RUNPATH" sh -c "readelf -d b/app | grep -q 'RUNPATH.*ORIGIN/../lib'"
check "LeptOS platform: no -ldl" sh -c "! readelf -d b/app | grep -q libdl"

echo "$fails failed"
exit "$fails"
