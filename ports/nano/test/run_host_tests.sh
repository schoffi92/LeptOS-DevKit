#!/bin/sh
# run_host_tests.sh - nano and ncurses as the pack has them, built for this
# machine (Linux or WSL), tried on a screen that does only what LeptOS's
# Terminal does (leptos_term.py):
#
#   - ncurses from ports/ncurses/upstream (patched: the LeptOS entry) with
#     the same fallbacks and no terminfo files, as build.sh makes it;
#   - nano from ports/nano/upstream (patched), linked with leptos.c, with
#     -D__LeptOS__ so the patch's LeptOS branches are compiled;
#   - nano_pty.py: nano in a pseudo-terminal with TERM=ansi, typing, saving,
#     scrolling, search, syntax colouring; every escape it sends must be one
#     the Terminal knows;
#   - stand_ins.c: leptos.c's basename, dirname, getpwent, gethostname and
#     ttyname_r.
#
#   ./run_host_tests.sh      needs ../build.sh run first (the sources and
#                            ncurses's tic); WORK (/tmp/leptos-nano-tests)
set -e

HERE=$(cd "$(dirname "$0")" && pwd)
PORT=$(cd "$HERE/.." && pwd)
DK=$(cd "$PORT/../.." && pwd)
NCPORT=$DK/ports/ncurses
W=${WORK:-/tmp/leptos-nano-tests}
JOBS=${JOBS:-6}
[ -d "$PORT/upstream/.git" ] && [ -x "$NCPORT/build-host/progs/tic" ] || {
    echo "run_host_tests.sh: run ../build.sh first" >&2; exit 1; }
FALLBACKS=$(sed -n 's/^FALLBACKS=//p' "$NCPORT/build.sh")

rm -rf "$W"
mkdir -p "$W/nc" "$W/nano" "$W/run"

# ncurses, for this machine, as build.sh configures it for LeptOS.
cd "$W/nc"
"$NCPORT/upstream/configure" --prefix="$W/nc-dist" --without-shared --without-cxx \
    --without-cxx-binding --without-ada --without-progs --without-tests \
    --without-manpages --without-debug --enable-widec --disable-database \
    --disable-db-install --with-fallbacks="$FALLBACKS" \
    --with-tic-path="$NCPORT/build-host/progs/tic" \
    --with-infocmp-path="$NCPORT/build-host/progs/infocmp" > configure.log
make -j"$JOBS" libs > make.log
mkdir -p "$W/nc-dist/include/ncursesw" "$W/nc-dist/lib/pkgconfig"
for d in include panel menu form; do
    make -C "$d" install.includes DESTDIR= > /dev/null
done
cp lib/libncursesw.a "$W/nc-dist/lib/"
cat > "$W/nc-dist/lib/pkgconfig/ncursesw.pc" <<EOF
Name: ncursesw
Description: ncurses for the tests
Version: 0
Libs: -L$W/nc-dist/lib -lncursesw
Cflags: -DNCURSES_STATIC -I$W/nc-dist/include/ncursesw -I$W/nc-dist/include
EOF

# nano, for this machine, with leptos.c.
cd "$W/nano"
gcc -O2 -Wall -D__LeptOS__ -c "$PORT/leptos.c" -o leptos.o
"$PORT/upstream/configure" CPPFLAGS=-D__LeptOS__ LIBS="$W/nano/leptos.o" \
    PKG_CONFIG_LIBDIR="$W/nc-dist/lib/pkgconfig" PKG_CONFIG_PATH= \
    --disable-nls --enable-utf8 > configure.log
make -j"$JOBS" > make.log

fails=0

# leptos.c's functions, with a passwd file of the test's.
cd "$W/run"
printf 'root:x:0:0:Administrator:/:/bin/sh\n# a comment\n\njack:x:1000:100:A user:/home/jack:/bin/sh\nguest:x:1001:100:A guest:/tmp\n' > passwd
gcc -O2 -Wall -DPASSWD_FILE="\"$W/run/passwd\"" -c "$PORT/leptos.c" -o leptos-test.o
gcc -O2 -Wall -o stand_ins "$HERE/stand_ins.c" leptos-test.o
./stand_ins < /dev/null || fails=$((fails + $?))

# nano on the Terminal's screen.
python3 "$HERE/nano_pty.py" "$W/nano/src/nano" "$PORT/upstream/syntax" "$W/run" \
    || fails=$((fails + $?))

echo "run_host_tests.sh: $fails failed"
exit "$fails"
