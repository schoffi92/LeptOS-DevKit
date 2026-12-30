#!/bin/sh
# build-leptos.sh - ncurses.lapp, built on LeptOS itself: for programs that
# are built there, ncurses's headers and static libraries in
# /apps/ncurses/include and lib, and the program tput. (build.sh, for Linux
# and WSL, leaves the libraries in dist/ instead.) Run by LeptOS's devkit,
# with ncurses's source unpacked in upstream/ and patched (ports/README.md).
#
# generated/ is what configure and ncurses's own tools make, tic among them
# (ports/mk-leptos.sh): the terminal descriptions are in fallback.c.
set -e
. ../leptos.sh
P=${PREFIX:-/apps/ncurses}                # LeptOS's devkit install --system: /usr/local
rm -rf build pack ncurses.lapp
mkdir -p build pack/include
check_leptos_cc
G=$PWD/generated
U=$PWD/upstream

for d in base tinfo tty widechar trace; do
    for f in upstream/ncurses/$d/*.c; do
        case ${f##*/} in
        # other systems' consoles, tic's half, tools for the build, tracing
        lib_driver.c|sigaction.c|alloc_entry.c|captoinfo.c|comp_expand.c|comp_parse.c|comp_scan.c) ;;
        lib_win32con.c|lib_win32util.c|make_hash.c|make_keys.c|parse_entry.c|tinfo_driver.c) ;;
        write_entry.c|widechars.c|lib_trace?*.c|trace_*.c) ;;
        *) echo "$f" ;;
        esac
    done
done > build/ncurses.list
echo upstream/ncurses/trace/lib_trace.c >> build/ncurses.list
for f in codes comp_captab comp_userdefs expanded fallback lib_gen lib_keyname names unctrl; do
    echo "generated/ncurses/$f.c"
done >> build/ncurses.list

set -- -O2 -w -DHAVE_CONFIG_H -D_GNU_SOURCE -D_DEFAULT_SOURCE -DNCURSES_STATIC \
    -I"$G/ncurses" -I"$G/include" -I"$U/ncurses" -I"$U/include"
compile ncurses build/ncurses.list -DBUILDING_NCURSES "$@"
archive libncursesw.a ncurses
for l in panel menu form; do
    for f in upstream/$l/*.c; do echo "$f"; done > build/$l.list
    compile $l build/$l.list "$@" -I"$U/$l"
    archive lib${l}w.a $l
done

# ---- tput --------------------------------------------------------------------
printf '#define PROG_CAPTOINFO "captoinfo"\n#define PROG_INFOTOCAP "infotocap"\n#define PROG_CLEAR "clear"\n#define PROG_RESET "reset"\n#define PROG_INIT "init"\n' > build/transform.h
for f in tput clear_cmd reset_cmd tparm_type transform tty_settings; do
    echo "upstream/progs/$f.c"
done > build/tput.list
compile tput build/tput.list "$@" -I"$PWD/build" -I"$U/progs"
archive libtput.a tput
echo 'const unsigned long posix_stack_size = 256 * 1024;' > build/stack.c
leptos-cc -o build/tput-program build/tput/tput.o build/stack.c build/libtput.a build/libncursesw.a
strip -o pack/tput build/tput-program

# ---- ncurses.lapp ------------------------------------------------------------
cp generated/include/curses.h generated/include/ncurses.h
set --
for h in curses eti form menu ncurses ncurses_dll panel term termcap unctrl; do
    f=generated/include/$h.h
    # as installed, the headers name each other by their folder
    sed -E 's/^(#[ ]*include <)(curses|eti|ncurses_dll|unctrl)\.h>/\1ncursesw\/\2.h>/' $f > pack/include/$h.h
    set -- "$@" "include/ncursesw/$h.h=pack/include/$h.h"
done
rm generated/include/ncurses.h
for l in ncurses panel menu form; do
    [ $l = ncurses ] && req= || req='Requires: ncursesw'
    printf '%s\n' "prefix=$P" 'libdir=${prefix}/lib' 'includedir=${prefix}/include' '' \
        "Name: ${l}w" "Description: ncurses, $l (wide characters, static)" 'Version: 6.6' "$req" \
        "Libs: -L\${libdir} -l${l}w" \
        'Cflags: -DNCURSES_STATIC -I${includedir}/ncursesw -I${includedir}' > pack/${l}w.pc
    set -- "$@" "lib/lib${l}w.a=build/lib${l}w.a" "lib/pkgconfig/${l}w.pc=pack/${l}w.pc"
done
mkpack ncurses.lapp manifest.json bin/tput=pack/tput share/doc/ncurses/LICENSE=LICENSE "$@"
rm -rf pack
