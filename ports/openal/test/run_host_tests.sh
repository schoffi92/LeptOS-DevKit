#!/bin/sh
# run_host_tests.sh - OpenAL Soft as the pack and dist/ have it (the same
# sources, patch and LeptOS backend), built for this machine (Linux or WSL),
# playing through audiod_standin.c: libgfx's audio calls over the same
# ring as LeptOS's audiod, drained at the stream's rate like a sound card.
#
#   - altest.c: the device's name and rate, a 440 Hz tone positioned on
#     the left and an 880 Hz one on the right;
#   - check_output.py: what the stand-in took: 44.1 kHz stereo, named
#     after the program, the tones' pitch and sides, no gaps, no
#     underruns; then the same with a small ring (1024 frames), and
#     with no audiod (no device opens).
#
#   ./run_host_tests.sh      needs ../build.sh run first (the patched
#                            sources and CMake); WORK (/tmp/leptos-openal-tests)
set -e

HERE=$(cd "$(dirname "$0")" && pwd)
PORT=$(cd "$HERE/.." && pwd)
DK=$(cd "$PORT/../.." && pwd)
W=${WORK:-/tmp/leptos-openal-tests}
CMAKE=$(cat "$PORT/build/.cmake" 2>/dev/null || echo cmake)
JOBS=${JOBS:-6}
[ -f "$PORT/upstream/alc/backends/leptos.cpp" ] || {
    echo "run_host_tests.sh: run ../build.sh first" >&2; exit 1; }

rm -rf "$W"
mkdir -p "$W/inc/rat" "$W/lib"
# <audio.h> and <rat/audio.h> only: the devkit's other headers are LeptOS's.
# (<rat/audio.h> has C11 _Static_assert, which LeptOS's headers, not
# glibc's, give C++ as static_assert.)
cp "$DK/include/audio.h" "$W/inc/"
cp "$DK/include/rat/audio.h" "$W/inc/rat/"
gcc -O2 -Wall -shared -fPIC -I"$W/inc" -o "$W/lib/libgfx.so" "$HERE/audiod_standin.c" -lpthread

"$CMAKE" -S "$PORT/upstream" -B "$W/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_FLAGS="-I$W/inc" \
    -DCMAKE_CXX_FLAGS="-I$W/inc -D_Static_assert=static_assert" \
    -DLIBTYPE=STATIC -DALSOFT_BACKEND_LEPTOS=ON -DALSOFT_UTILS=OFF -DALSOFT_EXAMPLES=OFF \
    -DALSOFT_INSTALL=OFF -DALSOFT_UPDATE_BUILD_VERSION=OFF > "$W/configure.log"
grep -q "LeptOS (audiod)" "$W/configure.log" || {
    echo "run_host_tests.sh: the LeptOS backend is not in the build" >&2; exit 1; }
"$CMAKE" --build "$W/build" -j"$JOBS" --target OpenAL > "$W/build.log"
g++ -O2 -o "$W/altest" -x c "$HERE/altest.c" -x none -I"$PORT/upstream/include" \
    "$W/build/libopenal.a" -L"$W/lib" -lgfx -lpthread -ldl -lm

cd "$W"
export LD_LIBRARY_PATH="$W/lib" ALSOFT_DRIVERS=leptos
fails=0
echo "== ring of 8192 frames"
AUDIOD_OUT="$W/out" ./altest || fails=$((fails + 1))
python3 "$HERE/check_output.py" "$W/out" || fails=$((fails + 1))
echo "== ring of 1024 frames"
AUDIOD_RING=1024 AUDIOD_OUT="$W/out2" ./altest > /dev/null || fails=$((fails + 1))
python3 "$HERE/check_output.py" "$W/out2" || fails=$((fails + 1))
echo "== no audiod"
AUDIOD_ABSENT=1 ./altest --absent || fails=$((fails + 1))
echo "run_host_tests.sh: $fails failed"
exit $fails
