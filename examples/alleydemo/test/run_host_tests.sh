#!/bin/sh
# run_host_tests.sh - Alley Demo drawn by Mesa on Linux or WSL, without a
# window (test/host_main.c), at 640x360:
# - frames at 5, 15 and 25 seconds into each level, without GL errors,
#   each looking as its level should (test/check_frames.py);
# - the same moment drawn twice gives the same picture (the demo is a
#   function of its time);
# - and, with the devkit here, the LeptOS build: every symbol it needs is
#   in LeptOS's libraries.
# The frames stay in test/shots, to look at. Needs gcc, Mesa's EGL and GL
# (libegl1-mesa-dev, libgl1-mesa-dev, libglu1-mesa-dev), zlib and python3.
cd "$(dirname "$0")/.." || exit 1
export LIBGL_ALWAYS_SOFTWARE=1      # llvmpipe: WSL's GPU driver has no surfaceless EGL
FAILED=0
pass() { echo "PASS $1"; }
fail() { echo "FAIL $1"; FAILED=$((FAILED + 1)); }

make -s host || { echo "run_host_tests.sh: cannot build test/host_alleydemo"; exit 1; }
rm -rf test/shots && mkdir -p test/shots/again
OUT=$(test/host_alleydemo test/shots 640 360)
echo "$OUT" | head -1
if echo "$OUT" | grep -q "GL error"; then
    fail "GL errors: $(echo "$OUT" | grep "GL error" | tr '\n' ' ')"
else
    pass "no GL errors in 12 frames"
fi
python3 test/check_frames.py test/shots || FAILED=$((FAILED + 1))

test/host_alleydemo test/shots/again 640 360 15 45 75 105 > /dev/null
for t in 015.0 045.0 075.0 105.0; do
    if cmp -s test/shots/alley-$t.png test/shots/again/alley-$t.png; then
        pass "the same at $t s, drawn again"
    else
        fail "different at $t s, drawn again"
    fi
done

DEVKIT=../..
if [ -x $DEVKIT/bin/leptos-cc ]; then
    make -s alleydemo || fail "the LeptOS build"
    nm -D --undefined-only alleydemo | awk '{print $2}' | sort > test/shots/imports
    for l in libSDL2.so libGLU.so libGL.so libz.so libc.so; do
        f=$(ls $DEVKIT/lib/$l* 2>/dev/null | head -1)
        [ -n "$f" ] && nm -D --defined-only "$f" | awk '{print $3}'
    done | sort -u > test/shots/exports
    MISSING=$(comm -23 test/shots/imports test/shots/exports)
    if [ -z "$MISSING" ]; then
        pass "the LeptOS build finds all $(wc -l < test/shots/imports) symbols it needs"
    else
        fail "the LeptOS build needs what LeptOS lacks: $(echo $MISSING)"
    fi
fi
echo "run_host_tests.sh: $FAILED failed"
[ $FAILED -eq 0 ]
