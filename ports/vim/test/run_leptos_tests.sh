#!/bin/bash
# run_leptos_tests.sh - the pack's vim and xxd with LeptOS's own C library, in
# the simulator on Linux or WSL (../build.sh first).
HERE=$(cd "$(dirname "$0")/.." && pwd)
. "$HERE/../simulator.sh"
mkdir -p "$W/app/share/vim"; cp "$HERE"/build/share/vim/* "$W/app/share/vim/"
mkdir -p "$ROOT/tmp/t/sub" "$ROOT/tmp/home"; D=$ROOT/tmp/t
# The runtime files, where the pack would have them.
mkdir -p "$ROOT/apps/vim/share"; cp -r "$W/app/share/vim" "$ROOT/apps/vim/share/"
seq 1000 > "$D/n.txt"; printf 'int main(void)\n{\nreturn 0;\n}\n' > "$D/a.c"
printf 'one\ntwo\n' > "$D/keep"; chmod 640 "$D/keep"
# Files whose numbers share the 16 bits that stat tells: 70000 apart
python3 - "$D/sub" <<'P'
import os, sys
for i in range(40): open('%s/%d.txt' % (sys.argv[1], i), 'w').write('file %d\n' % i)
P
cat > "$D/run.vim" <<'V'
let out = []
call add(out, 'runtime ' . (isdirectory($VIMRUNTIME) && filereadable($VIMRUNTIME . '/syntax/c.vim')))
syntax on
filetype plugin indent on
edit a.c
call add(out, 'encoding ' . &encoding)
call add(out, 'filetype ' . &filetype)
call add(out, 'syntax ' . synIDattr(synID(1, 1, 1), 'name'))
normal gg=G
call add(out, 'indent ' . getline(3))
write
for i in range(40)
  execute 'edit sub/' . i . '.txt'
  if getline(1) !=# 'file ' . i | call add(out, 'WRONG BUFFER ' . i) | endif
endfor
call add(out, 'buffers ' . len(filter(range(1, bufnr('$')), 'bufexists(v:val)')))
edit keep
call setline(1, 'ONE')
write
call add(out, 'link ' . bufnr('./sub/../keep') . ' ' . (bufnr('./sub/../keep') == bufnr('keep')))
help options.txt
call add(out, 'help ' . expand('%:t'))
helpclose
setlocal spell spelllang=en
call add(out, 'spell ' . spellbadword('hello wrld')[0])
call add(out, 'regexp ' . substitute('foobar', '\v(o+)', '<\1>', ''))
def Fast(): number
  var n = 0
  for i in range(10000)
    n += i
  endfor
  return n
enddef
call add(out, 'vim9 ' . Fast())
edit undo.txt
call setline(1, 'a')
set undofile undodir=.
write
call add(out, 'undofile ' . filereadable(undofile('undo.txt')))
call add(out, 'json ' . json_encode({'a': [1, 2]}))
call add(out, 'sha ' . sha256('abc')[0:7])
call writefile(out, 'result')
qall!
V
simulate <<S
cd /tmp/t; export HOME=/tmp/home TERM=xterm-256color
echo "== version"; \$R/vim --version | grep -v '^Compil\|^Link'
echo "== first"; \$R/vim -N -u NONE -i NONE -es -c 'qall!' ; echo \$?; ls /tmp/home/.cache
echo "== script"; \$R/vim -N -u NONE -i /tmp/home/.viminfo -es -S run.vim; echo \$?
echo "== again"; \$R/vim -N -u NONE -i NONE -es -c '%s/1/X/g' -c 'w! m.txt' -c 'qall!' n.txt; echo \$?
echo "== screen"; \$R/vim -N -u NONE -i NONE -c 'set nu' -c 'redraw' -c 'qall!' n.txt
echo ""
echo "== crypt"; \$R/vim -N -u NONE -i NONE -es -c 'set cm=blowfish2 key=secret' -c 'w c.txt' -c 'qall!' keep; head -c 12 c.txt; echo
echo "== xxd"; \$R/xxd -p keep; \$R/xxd keep | \$R/xxd -r | cat
echo "== end"
S
check version 1 "$(part version | grep -c 'Vi IMproved 9.2')"
check "the first run unpacks the runtime files" "1 0 vim-$(cat "$HERE/build/share/vim/runtime.id")/" "$(part version | grep -c unpacking) $(part first | xargs)"
check "all of them" "" "$(mkdir "$W/rt"; tar -xzf "$HERE/build/share/vim/runtime.tar.gz" -C "$W/rt"; diff -rq "$W/rt" "$ROOT/tmp/home/.cache/vim-$(cat "$HERE/build/share/vim/runtime.id")")"
check "a script: files, syntax, help, spelling, undo, Vim9" "runtime 1
encoding utf-8
filetype c
syntax cType
indent 	return 0;
buffers 42
link 1
help options.txt
spell wrld
regexp f<oo>bar
vim9 49995000
undofile 1
json {\"a\":[1,2]}
sha ba7816bf" "$(sed 's/^link [0-9]* /link /; s/^buffers 4[0-9]/buffers 42/' "$D/result")"
check "permissions stay" 640 "$(stat -c %a "$D/keep")"
check "what was written" "ONE two" "$(xargs < "$D/keep")"
check "later runs unpack nothing" 0 "$(part again)"
check "editing" "$(seq 1000 | sed 's/1/X/g' | sha256sum)" "$(sha256sum < "$D/m.txt")"
check "a screen" yes "$(part screen | grep -q ' 23 .*23' && echo yes)"
check "encryption" 'VimCrypt~03!' "$(part crypt)"
check "xxd" "$(od -An -tx1 "$D/keep" | tr -d ' \n') ONE two" "$(part xxd | xargs)"
[ $bad = 0 ] || tail -c 6000 "$W/out"
finish
