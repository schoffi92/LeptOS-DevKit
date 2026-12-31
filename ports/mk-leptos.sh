#!/bin/sh
# mk-leptos.sh PORT... - bring up to date what a port's build-leptos.sh takes
# from the repository, because LeptOS cannot make it: config-leptos.h, which
# configure writes, and for ncurses the files its own tools generate.
#
#   ports/ncurses/build.sh && ports/mk-leptos.sh ncurses
#
# On Linux or WSL, after the port's build.sh: it copies from its build folder.
# Needed when the port's version, its patch or its options change, or the
# devkit's libc. configure ran with gcc and LeptOS compiles with TinyCC; where
# the two differ it says so below.
set -e
cd "$(dirname "$0")"

# config.h without the hundreds of lines on what LeptOS lacks.
config() {
    { echo "/* config-leptos.h - $1's config.h on LeptOS, for build-leptos.sh."
      echo " * Made by ports/mk-leptos.sh: do not edit. */"
      grep -v -e '^/\* #undef .*\*/$' -e '^$' "$2"; } > "$1/config-leptos.h"
    echo "$1/config-leptos.h"
}

for port; do
    b=$port/build
    [ -d "$b" ] || { echo "mk-leptos.sh: no $b: run $port/build.sh first" >&2; exit 1; }
    case $port in
    rsync)
        config rsync "$b/config.h" ;;
    dropbear)
        # HAVE_BASENAME: Dropbear's own, as <libgen.h> is left out (build.sh)
        # and nothing would declare the libc's.
        grep -v '^#define HAVE_BASENAME ' "$b/config.h" > "$b/config.h.leptos"
        config dropbear "$b/config.h.leptos" ;;
    nano)
        # Only what nano's own sources ask for. The rest is gnulib's, which
        # fills gaps LeptOS's libc does not have: nano builds there without it.
        grep -hoE '\b[A-Z_][A-Z0-9_]{3,}\b' nano/upstream/src/*.[ch] | sort -u > "$b/words"
        awk 'NR == FNR { w[$1] = 1; next } /^#define / && ($2 in w)' "$b/words" "$b/config.h" > "$b/config.h.leptos"
        config nano "$b/config.h.leptos" ;;
    ncurses)
        rm -rf ncurses/generated
        mkdir -p ncurses/generated/include ncurses/generated/ncurses
        cp "$b"/include/*.h ncurses/generated/include/
        cp "$b"/ncurses/*.[ch] ncurses/generated/ncurses/
        rm ncurses/generated/ncurses/link_test.c
        chmod 644 ncurses/generated/*/*
        # The generators write their own paths into comments: not this PC's.
        sed -i "s|$PWD/ncurses/upstream/||g" ncurses/generated/*/*
        echo "ncurses/generated/" ;;
    nasm)
        grep -v '^#define HAVE___BUILTIN_PREFETCH ' "$b/config.h" > "$b/config.h.leptos"      # not in TinyCC
        config nasm "$b/config.h.leptos" ;;
    xz)
        # Not what TinyCC lacks: SSE, carry-less products, __builtin_assume_aligned.
        grep -vE '^#define HAVE_(CPUID_H|IMMINTRIN_H|USABLE_CLMUL|_MM_MOVEMASK_EPI8|__BUILTIN_ASSUME_ALIGNED) ' "$b/config.h" > "$b/config.h.leptos"
        config xz "$b/config.h.leptos" ;;
    schismtracker)
        # Not SSE and AVX, nor _Float32 and the like: TinyCC has none of them.
        grep -vE '^#define (SCHISM_(SSE2|SSE41|AVX2|AVX512BW)|HAVE_GCC[0-9]+_[0-9]+_ATOMICS|SIZEOF__FLOAT(32|64|64X)|SIZEOF___FLOAT80) ' "$b/build-config.h" > "$b/config.h.leptos"
        config schismtracker "$b/config.h.leptos" ;;
    vnc)
        { echo "/* rfbconfig-leptos.h - LibVNCServer's rfbconfig.h on LeptOS, for build-leptos.sh."
          echo " * Made by ports/mk-leptos.sh: do not edit. */"
          grep -v -e '^/\* *#undef .*\*/$' -e '^$' "$b/lib/include/rfb/rfbconfig.h"; } > vnc/rfbconfig-leptos.h
        echo vnc/rfbconfig-leptos.h ;;
    vim)
        config vim "$b/config.h" ;;
    cpython-3.13)
        c=$b/leptos
        { echo "/* config-leptos.h - CPython's pyconfig.h on LeptOS, for build-leptos.sh: without"
          echo " * what gcc has and TinyCC has not. Made by ports/mk-leptos.sh: do not edit. */"
          grep '^#' "$c/pyconfig.h" | grep -vE '^#define (HAVE_GCC_ASM_FOR_X87|HAVE_GCC_UINT128_T|HAVE___UINT128_T) '
          cat <<'EOF'
/* TinyCC has _Thread_local, though not <threads.h>. */
#undef __STDC_NO_THREADS__
/* TinyCC's <stdatomic.h> has all but one of the gcc names that pyatomic_gcc.h uses. */
#include <stdatomic.h>
#ifndef __atomic_exchange_n
#define __atomic_exchange_n(object, desired, order) atomic_exchange_explicit(object, desired, order)
#endif
#define _Py_USE_GCC_BUILTIN_ATOMICS 1
EOF
        } > cpython-3.13/config-leptos.h
        { echo "/* Generated from Modules/config.c.in by makesetup, for LeptOS (ports/mk-leptos.sh). */"
          sed 1d "$c/Modules/config.c"; } > cpython-3.13/config-leptos.c
        # Not this PC's paths.
        sed -e "s|$(cd .. && pwd)/bin/leptos-cc|leptos-cc|g" -e "s|$(cd "$b" && pwd)|/build|g" -e "s|$(cd "$b" && pwd -P)|/build|g" \
            -e "s|$(cd .. && pwd)|/devkit|g" "$c"/build/lib.*/_sysconfigdata_*.py > cpython-3.13/sysconfigdata-leptos.py
        echo "cpython-3.13/config-leptos.h, config-leptos.c, sysconfigdata-leptos.py"
        # The list of sources is kept by hand: a new version may have others.
        ( cd "$c" && find . -name '*.o' | sed 's|^\./||; s|\.o$||' | grep -v '^Programs/_\|_noop$\|/getpath$\|^Modules/config$' | LC_ALL=C sort ) > "$b/objects"
        sed 's|^[a-z]* ||; s|\.c$||' cpython-3.13/sources-leptos.txt | LC_ALL=C sort -u | LC_ALL=C comm -13 - "$b/objects" |
            sed 's|^|not in sources-leptos.txt: |' ;;
    *)
        echo "mk-leptos.sh: $port: rsync, dropbear, nano, ncurses, nasm, xz, vim, schismtracker, vnc or cpython-3.13" >&2; exit 1 ;;
    esac
done
