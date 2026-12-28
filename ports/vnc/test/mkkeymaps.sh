#!/bin/sh
# mkkeymaps.sh - make ../keymaps.h again, after a new devkit: what LeptOS's
# display server types for every key of every layout. On Linux or WSL.
set -e
. "$(dirname "$0")/lib.sh"
sim_setup
"$DK/bin/leptos-cc" -O2 -Wall -o "$WORK/reckeys" "$HERE/reckeys.c" "$PORT/sys.c" -lgfx
sim -- sh -c "/bin/leptrun $DK/lib $WORK/reckeys" > "$WORK/keymaps.log" 2>&1
sed -n '/^\/\* Made by/,$p' "$WORK/keymaps.log" > "$WORK/keymaps.h"
[ "$(grep -c '^};' "$WORK/keymaps.h")" = 5 ] || { cat "$WORK/keymaps.log" >&2; exit 1; }
cp "$WORK/keymaps.h" "$PORT/keymaps.h"
