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
    *)
        echo "mk-leptos.sh: $port: rsync, dropbear, nano or ncurses" >&2; exit 1 ;;
    esac
done
