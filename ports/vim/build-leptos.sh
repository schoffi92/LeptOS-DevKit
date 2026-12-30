#!/bin/sh
# build-leptos.sh - vim.lapp, built on LeptOS itself (build.sh is for Linux
# and WSL, and says what the options are for). Run by LeptOS's devkit, with
# Vim's source unpacked in upstream/ and patched, and ncurses installed
# (ports/README.md). config-leptos.h is configure's config.h
# (ports/mk-leptos.sh).
set -e
. ../leptos.sh
rm -rf build pack vim.lapp
mkdir -p build/gen upstream/src/auto pack
check_leptos_cc
NC=$(where ncurses)
U=$PWD/upstream/src

rm -f "$U/auto/config.h" "$U/auto/osdef.h"
cp config-leptos.h "$U/auto/config.h"            # there: xdiff names it ../auto/config.h
echo '/* nothing missing */' > "$U/auto/osdef.h"
cat > build/gen/pathdef.c <<'C'
#include "vim.h"
char_u *default_vim_dir = (char_u *)"/apps/vim/share/vim";
char_u *default_vimruntime_dir = (char_u *)"";
char_u *all_cflags = (char_u *)"leptos-cc -DHAVE_CONFIG_H";
char_u *all_lflags = (char_u *)"leptos-cc -lz -lncursesw";
char_u *compiled_user = (char_u *)"ports/vim, on LeptOS";
char_u *compiled_sys = (char_u *)"";
C

for f in alloc arabic arglist autocmd beval blob blowfish buffer bufwrite change channel charset \
         cindent clientserver clipboard cmdexpand cmdhist crypt crypt_zip debugger dict diff \
         digraph drawline drawscreen edit eval evalbuffer evalfunc evalvars evalwindow ex_cmds \
         ex_cmds2 ex_docmd ex_eval ex_getln fileio filepath findfile float fold fuzzy gc getchar; do
    echo "upstream/src/$f.c"
done > build/vim.list
for f in gui_xim hardcopy hardcopy_pango hardcopy_postscript hashtab help highlight if_cscope \
         if_xcmdsrv image image_kitty image_sixel indent insexpand job json linematch list locale \
         logfile main map mark match mbyte memfile memline menu message misc1 misc2 mouse move \
         normal ops option optionstr os_unix popupmenu popupwin profiler pty quickfix regexp; do
    echo "upstream/src/$f.c"
done >> build/vim.list
for f in register screen scriptfile search session sha256 sign socketserver sound spell \
         spellfile spellsuggest strings syntax tabpanel tag term terminal testing textformat \
         textobject textprop time tuple typval ui undo usercmd userfunc version vim9class \
         vim9cmds vim9compile vim9execute vim9expr vim9generics vim9instr vim9script vim9type \
         viminfo window xdiff/xdiffi xdiff/xemit xdiff/xhistogram xdiff/xpatience \
         xdiff/xprepare xdiff/xutils; do
    echo "upstream/src/$f.c"
done >> build/vim.list
printf '%s\n' build/gen/pathdef.c leptos.c >> build/vim.list
for f in upstream/src/libvterm/src/*.c; do echo "$f"; done > build/vterm.list

set -- -O2 -w -DHAVE_CONFIG_H -D_GNU_SOURCE -D_REENTRANT -DNCURSES_STATIC -I"$PWD/build/gen" \
    -I"$U" -I"$U/proto" -I$NC/include/ncursesw -I$NC/include
compile vim build/vim.list "$@"
# apart: mouse.c is another mouse.c
compile vterm build/vterm.list "$@" -I"$U/libvterm/include" -DINLINE= -DVSNPRINTF=vim_vsnprintf \
    -DSNPRINTF=vim_snprintf -DIS_COMBINING_FUNCTION=utf_iscomposing_uint -DWCWIDTH_FUNCTION=utf_uint2cells
archive libvim.a vim
archive libvterm.a vterm
leptos-cc -o build/vim-program build/vim/main.o build/vim/leptos.o build/libvim.a build/libvterm.a \
    build/libvim.a $NC/lib/libncursesw.a -lz -lm
strip -o pack/vim build/vim-program
leptos-cc -O2 -w -o build/xxd "$U/xxd/xxd.c"
strip -o pack/xxd build/xxd

# ---- The runtime files, without the same ones as in build.sh ------------------
(
    cd upstream/runtime
    rm -rf bitmaps icons lang tools print syntax/testdir syntax/generator indent/testdir
    rm -rf gvim* vimlogo* vim[0-9]* hi*.png *.desktop *.info evim.vim mswin.vim macmap.vim Makefile
    rm -rf doc/*.info doc/Make* doc/todo.txt doc/version[5-9].txt spell/*.mak spell/en.ascii.* spell/en.latin1.*
    for d in spell/??; do rm -rf "$d"; done     # a command line holds 64 words
    find doc -name '*.[1acmpv]*' > ../../build/remove
    find tutor -type f ! -name tutor1 ! -name tutor2 ! -name tutor.vim ! -name 'tutor.tutor*' | grep -v /en/ >> ../../build/remove
    while read -r f; do rm -f "$f"; done < ../../build/remove
    grep -v '	todo\.txt	' doc/tags | grep -v '	version[5-9]\.txt	' > ../../build/tags
    cp ../../build/tags doc/tags.new
    mv doc/tags.new doc/tags
    find . -type f | sort > ../../build/runtime.list
)
lua mkruntime.lua upstream/runtime build/runtime.list build/runtime.tar
sha256sum build/runtime.tar | cut -c1-16 > pack/runtime.id
gzip -9 -c build/runtime.tar > pack/runtime.tar.gz

mkpack vim.lapp manifest.json bin/vim=pack/vim bin/xxd=pack/xxd share/vim/runtime.tar.gz=pack/runtime.tar.gz \
    share/vim/runtime.id=pack/runtime.id share/doc/vim/LICENSE=LICENSE
rm -rf pack
