#!/bin/sh
# build.sh - Vim for LeptOS, as a pack (vim.lapp): /apps/vim/bin/vim and xxd.
#
#   ./build.sh            fetch, patch, build: vim.lapp
#   ./build.sh clean      remove what it made
#
# Needs ports/ncurses built, and curl, git, gcc, make, python3 and binutils: run it on Linux or in
# WSL. The pack is signed with $PACK_KEY (default ~/.config/leptos/pack.key)
# if that exists (docs/pack_keys.md).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
NAME=vim
VERSION=9.2.1611
URL=https://github.com/vim/vim/archive/refs/tags/v$VERSION.tar.gz
SHA256=a4478176d1fc0d3adcef3ccdb32c72c8fd6179773253508d359e293613376be4
. "$HERE/../port.sh"

build() {
    mkdir -p pack/bin pack/share/vim pack/share/doc/vim
    use_port ncurses ports/ncurses/dist/lib/libncursesw.a
    cp -r "$DK/ports/ncurses/dist" nc
    CC=$T/dk/bin/leptos-cc
    "$CC" -O2 -Wall -c "$HERE/leptos.c" -o leptos.o
    cd src/src
    # What configure would run a program to find out.
    CC=$CC CPPFLAGS="$ND -D_GNU_SOURCE -I$T/nc/include -I$T/nc/include/ncursesw -DNCURSES_STATIC" \
    LDFLAGS="-L$T/nc/lib" LIBS="$T/leptos.o -lz" log configure ./configure $X --prefix=/apps/vim \
        --with-features=huge --with-tlib=ncursesw --with-compiledby="the LeptOS devkit" \
        --without-x --disable-gui --without-wayland --disable-nls --disable-netbeans \
        --disable-gpm --disable-sysmouse --disable-selinux --disable-libsodium --disable-canberra \
        vim_cv_toupper_broken=no vim_cv_terminfo=yes vim_cv_tgetent=zero vim_cv_getcwd_broken=no \
        vim_cv_timer_create=no vim_cv_timer_create_with_lrt=no vim_cv_stat_ignores_slash=no \
        vim_cv_memmove_handles_overlap=yes vim_cv_bcopy_handles_overlap=yes vim_cv_memcpy_handles_overlap=yes \
        vim_cv_tty_group=world vim_cv_tty_mode=0620 vim_cv_uname_r_output=1 vim_cv_uname_s_output=LeptOS \
        vim_cv_uname_m_output=x86_64 vim_cv_uname_p_output=x86_64
    log make make -j "$JOBS" vim xxd/xxd
    strip -o "$T/pack/bin/vim" vim
    cp auto/config.h "$T/config.h"      # for ports/mk-leptos.sh
    strip -o "$T/pack/bin/xxd" xxd/xxd
    cd "$T"
    # The runtime files, but not translations, nor what is for other systems,
    # a window or Vim's own developers. (A pack holds at most 256 files.)
    cd src/runtime
    rm -rf bitmaps icons lang tools print gvim* vimlogo* vim[0-9]* hi*.png *.desktop *.info evim.vim mswin.vim \
        macmap.vim Makefile doc/*.[1acmpv]* doc/*.info doc/Make* syntax/testdir syntax/generator indent/testdir \
        spell/??/ spell/*.mak spell/en.ascii.* spell/en.latin1.* doc/todo.txt doc/version[5-9].txt
    # (the spelling is UTF-8's; what was new in each version is 5 MB)
    grep -v '	\(todo\|version[5-9]\)\.txt	' doc/tags > "$T/tags"
    mv "$T/tags" doc/tags
    find tutor -type f ! -name 'tutor1' ! -name 'tutor2' ! -name 'tutor.vim' ! -name 'tutor.tutor*' ! -path '*/en/*' -delete
    python3 "$HERE/mkruntime.py" . "$T/pack/share/vim/runtime.tar.gz" > "$T/pack/share/vim/runtime.id"
    cp "$HERE/LICENSE" "$T/pack/share/doc/vim/"
}
port_main "$@"
