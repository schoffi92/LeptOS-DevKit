#!/bin/sh
# build.sh - ncurses for LeptOS: the static libraries (wide-character:
# ncursesw, panelw, menuw, formw) and their headers, in dist/, for nano and
# other full-screen terminal programs.
#
#   ./build.sh            fetch, patch, build: dist/
#   ./build.sh install    and put it in the devkit: include/ncursesw/,
#                         lib/lib{ncurses,panel,menu,form}w.a,
#                         lib/pkgconfig/{ncurses,panel,menu,form}w.pc
#   ./build.sh clean      remove what it made (not what it installed)
#
# The terminal descriptions are compiled into the library (fallbacks), so a
# program needs no terminfo files: LeptOS's Terminal (TERM=ansi, or
# leptos; leptos.patch adds it), and for logins over ssh xterm,
# xterm-256color, vt100, vt220, linux, screen, screen-256color,
# tmux-256color and dumb. Another TERM is not found (README.md).
#
# Needs curl, git, gcc, make and binutils: run it on Linux or in WSL.
set -e

VERSION=6.6
FALLBACKS=leptos,xterm-256color,xterm,vt100,vt220,linux,screen,screen-256color,tmux-256color,dumb
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
SRC=$HERE/upstream
HOSTB=$HERE/build-host
BUILD=$HERE/build
DIST=$HERE/dist
JOBS=${JOBS:-6}
MODE=$1

if [ "$MODE" = clean ]; then
    rm -rf "$SRC" "$HOSTB" "$BUILD" "$DIST"
    exit 0
fi

# ---- Source ------------------------------------------------------------
# The release as a git repository ("pristine"), so the patch applies with
# git apply and test/run_host_tests.sh can tell it is there.
if [ ! -d "$SRC/.git" ]; then
    rm -rf "$SRC"
    mkdir -p "$SRC"
    fetch_tar "https://ftp.gnu.org/gnu/ncurses/ncurses-$VERSION.tar.gz" \
        355b4cbbed880b0381a04c46617b7656e362585d52e9cf84a67e2009b749ff11 "$SRC" --strip-components=1
    git -C "$SRC" init -q
    git -C "$SRC" config core.autocrlf false
    git -C "$SRC" add -A
    git -C "$SRC" -c user.name=build -c user.email=build@localhost commit -q -m pristine
fi
cd "$SRC"
if git apply --check "$HERE/leptos.patch" 2>/dev/null; then
    git apply "$HERE/leptos.patch"
elif ! git apply --reverse --check "$HERE/leptos.patch" 2>/dev/null; then
    echo "build.sh: leptos.patch applies neither way to $SRC: is it $VERSION?" >&2
    exit 1
fi                                      # (else: already applied)

# ---- tic and infocmp for this machine ------------------------------------
# The fallbacks are made at build time by running ncurses's own tic and
# infocmp, of this version, on misc/terminfo.src.
if [ ! -x "$HOSTB/progs/infocmp" ] || [ "$HERE/leptos.patch" -nt "$HOSTB/progs/infocmp" ]; then
    rm -rf "$HOSTB"
    mkdir -p "$HOSTB"
    cd "$HOSTB"
    "$SRC/configure" --without-shared --without-cxx --without-cxx-binding \
        --without-ada --without-tests --without-manpages --enable-widec \
        --disable-db-install > configure.log
    make -j"$JOBS" > make.log
fi

# ---- The libraries for LeptOS -------------------------------------------
# --disable-database: no terminfo files are looked for, only the fallbacks.
# --host differs from --build, so configure does not run what it compiles.
rm -rf "$BUILD"
mkdir -p "$BUILD"
cd "$BUILD"
"$SRC/configure" --host=x86_64-leptos-linux-gnu --build="$("$SRC/config.guess")" \
    CC="$DK/bin/leptos-cc" AR=ar RANLIB=ranlib CFLAGS=-O2 --with-build-cc=gcc \
    --prefix= --without-shared --without-cxx --without-cxx-binding \
    --without-ada --without-progs --without-tests --without-manpages \
    --without-debug --enable-widec --disable-database --disable-db-install \
    --with-fallbacks="$FALLBACKS" \
    --with-tic-path="$HOSTB/progs/tic" --with-infocmp-path="$HOSTB/progs/infocmp" \
    > configure.log
make -j"$JOBS" libs > make.log

# ---- dist/ -----------------------------------------------------------------
rm -rf "$DIST"
for d in include panel menu form; do
    make -C "$d" install.includes DESTDIR="$DIST" > /dev/null
done
mkdir -p "$DIST/lib/pkgconfig"
for l in ncurses panel menu form; do
    cp "lib/lib${l}w.a" "$DIST/lib/"
    case $l in
        ncurses) desc="terminal-independent screen handling"; req= ;;
        *)       desc="ncurses add-on library $l"; req="Requires: ncursesw" ;;
    esac
    cat > "$DIST/lib/pkgconfig/${l}w.pc" <<EOF
prefix=\${pcfiledir}/../..
libdir=\${prefix}/lib
includedir=\${prefix}/include

Name: ${l}w
Description: $desc (wide characters, static)
Version: $VERSION
$req
Libs: -L\${libdir} -l${l}w
Cflags: -DNCURSES_STATIC -I\${includedir}/ncursesw -I\${includedir}
EOF
done

port_made ncurses

# ---- install: into the devkit --------------------------------------------
if [ "$MODE" = install ]; then
    mkdir -p "$DK/include" "$DK/lib/pkgconfig"
    rm -rf "$DK/include/ncursesw"
    cp -R "$DIST/include/ncursesw" "$DK/include/"
    for l in ncurses panel menu form; do
        cp "$DIST/lib/lib${l}w.a" "$DK/lib/"
        cp "$DIST/lib/pkgconfig/${l}w.pc" "$DK/lib/pkgconfig/"
    done
    echo "installed: include/ncursesw/, lib/lib{ncurses,panel,menu,form}w.a, lib/pkgconfig/*w.pc"
fi
echo "dist/: done"
