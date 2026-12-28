#!/bin/bash
# run_leptos_tests.sh - the pack's nasm and ndisasm with LeptOS's own C
# library, in the simulator on Linux or WSL (../build.sh first): NASM's own
# test sources, each in two formats, against the same NASM built for this
# machine. Every file must come out the same, and every message. In PARTS (4)
# simulators at once.
HERE=$(cd "$(dirname "$0")/.." && pwd)
if [ -z "$PART" ]; then
    export PARTS=${PARTS:-4} NASMSRC; NASMSRC=$(mktemp -d)
    trap 'rm -rf "${NASMSRC:?}"' EXIT
    "$HERE/build.sh" source "$NASMSRC/src"
    (cd "$NASMSRC/src" && ./configure > /dev/null && make -j "${JOBS:-6}" nasm ndisasm) > "$NASMSRC/log" 2>&1 || { tail "$NASMSRC/log"; exit 1; }
    for i in $(seq "$PARTS"); do PART=$i bash "$0" > "$NASMSRC/$i" 2>&1 || touch "$NASMSRC/failed" & done
    wait; cat $(seq -f "$NASMSRC/%g" "$PARTS")
    [ ! -e "$NASMSRC/failed" ]; exit
fi
. "$HERE/../simulator.sh"
SRC=$NASMSRC/src
D=$ROOT/tmp/t; mkdir "$D"
cp "$SRC"/test/*.asm "$SRC"/test/*.data "$SRC"/test/*.inc "$D/" 2> /dev/null
cp "$SRC"/travis/test/*.{asm,inc,i,bin} "$D/" 2> /dev/null
# Left out: what holds the time and listings of up to 46 MB, and a source that
# includes itself until there are no descriptors (LeptOS words that otherwise).
(cd "$D" && grep -lE '__\?*(DATE|TIME|POSIX|UTC)' *.asm | xargs -r rm
    rm -f memleak.asm mostsecs.asm moresecs.asm manysecs.asm br3092924.asm include-self.asm)
cp -r "$D" "$W/t"
cd "$W/t" || exit 1
mine=$(ls *.asm | awk -v n="$PARTS" -v p="$PART" 'NR % n == p % n' | xargs)
all() {     # NASM NDISASM
    i=0
    for f in $mine; do
        i=$(((i + 1) % 5))
        case $i in 0) o=bin ;; 1) o=win64 ;; 2) o=elf32 ;; 3) o=macho64 ;; 4) o=obj ;; esac
        $1 -f elf64 -l $f.lst -o $f.o $f 2> $f.err; echo "$f elf64 $?"
        $1 --reproducible -f $o -o $f.$o $f 2> $f.$o.err; echo "$f $o $?"
    done
    $2 -b 64 code > code.dis; $2 -b 16 code > code16.dis
}
{ declare -f all | sed 's/^all ()/all()/'; echo "mine='$mine'; cd /tmp/t; echo '== all'; all \"\$R/nasm\" \"\$R/ndisasm\"; echo '== end'"; } > "$W/go"
for f in $mine; do "$SRC/nasm" -f elf64 -o "$W/o" "$f" 2> /dev/null && cat "$W/o"; done > code     # to disassemble
cp code "$D/"
all "$SRC/nasm" "$SRC/ndisasm" > "$W/want"
LIMIT=250 simulate < "$W/go"
check "$(echo $mine | wc -w) sources in 2 formats: exit statuses" "$(cat "$W/want")" "$(part all)"
check "every file, listing, message and disassembly" "" "$(diff -rq "$W/t" "$D" | head)"
check "there were files" yes "$([ "$(ls "$D"/*.o | wc -l)" -gt 30 ] && echo yes)"
finish
