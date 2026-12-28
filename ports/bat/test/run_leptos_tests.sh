#!/bin/bash
# run_leptos_tests.sh - bat with LeptOS's own C library, in the simulator on
# Linux or WSL (../build.sh first).
HERE=$(cd "$(dirname "$0")/.." && pwd)
PROGRAM=bat
. "$HERE/../rust/test/simulator.sh"
printf '#include <stdio.h>\nint main(void)\n{\n    puts("hello");\t/* ő */\n    return 0;\n}\n' > "$ROOT/tmp/a.c"
printf 'import os\nprint(os.name)\n' > "$ROOT/tmp/b.py"
seq 5000 > "$ROOT/tmp/long.txt"
mkdir -p "$ROOT/tmp/home"
printf '%%YAML 1.2\n---\nname: Mine\nfile_extensions: [mine]\nscope: source.mine\ncontexts:\n  main:\n    - match: word\n      scope: keyword.mine\n' > "$ROOT/tmp/Mine.sublime-syntax"
simulate <<'S'
cd /tmp; export HOME=/tmp/home
echo "== version"; $R --version
echo "== plain"; $R a.c b.py | cat
echo "== colors"; $R --paging=never --color=always --style=numbers a.c
echo "== decorated"; $R --paging=never --decorations=always --color=never --terminal-width=60 b.py | cat
echo "== range"; $R -p --color never -r 10:12 long.txt | cat
echo "== stdin"; cat b.py | $R -l py --color=always -p | cat
echo "== list"; $R --list-languages | wc -l
echo "== themes"; $R --list-themes --color never | grep -c .
echo "== none"; $R nothing 2>&1; echo $?
mkdir -p home/.config/bat/syntaxes home/.config/bat/themes; cp Mine.sublime-syntax home/.config/bat/syntaxes/
echo "== cache"; $R cache --build; $R --list-languages | grep Mine; $R cache --clear > /dev/null; echo $?
echo "== config"; $R --config-file; $R --generate-config-file > /dev/null; ls home/.config/bat/config
echo "== show"; $R -A --color never --decorations never a.c | cat
echo "== diagnostic"; $R --diagnostic | grep -c .
echo "== end"
S
check version "bat 0.27.0" "$(part version)"
check "in a pipe: as cat" "$(cat "$ROOT/tmp/a.c" "$ROOT/tmp/b.py")" "$(part plain)"
check "syntax colors" yes "$(part colors | grep -q $'\e\\[38;5;[0-9]*m.*puts' && echo yes)"
check "a frame with the name and line numbers" "1 1" "$(part decorated | grep -c 'File: b.py') $(part decorated | grep -c '1 .* import os')"
check "-r" "10 11 12" "$(part range | xargs)"
check "from standard input, with -l" yes "$(part stdin | grep -q $'\e\\[' && echo yes)"
check "languages" yes "$([ "$(part list)" -gt 150 ] && echo yes)"
check "themes" yes "$([ "$(part themes)" -gt 20 ] && echo yes)"
check "no such file" 1 "$(part none | tail -1)"
check "a syntax of one's own" "1 0" "$(part cache | grep -c '^Mine') $(part cache | tail -1)"
check "the configuration" "/tmp/home/.config/bat/config home/.config/bat/config" "$(part config | xargs)"
check "-A" 1 "$(part show | grep -c '├┤')"
[ $bad = 0 ] || tail -c 5000 "$W/out"
finish
