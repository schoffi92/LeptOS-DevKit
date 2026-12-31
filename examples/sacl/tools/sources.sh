# SPDX-License-Identifier: GPL-2.0-only
# sources.sh - what each program is made of, and the id of a pedal's effect.
# For build.sh, build-leptos.sh and the tests, which source it.
ENGINE="src/board.c src/links.c src/shelf.c src/effect.c src/cell.c src/wire.c src/pack.c src/json.c src/guard.c src/wav.c src/record.c"
CELL="tools/cell.c src/effect.c src/wire.c"
OUT="src/out.c src/protect.c"
APP="app/sacl.c app/player.c app/midi_in.c src/midi.c app/card.c app/output.c app/draw.c $ENGINE $OUT"
MIDI="tools/midi.c src/midi.c"
FXRUN="tools/fxrun.c src/guard.c src/wav.c src/record.c"

id() { sed -n 's/^ *"id": *"\([^"]*\)".*/\1/p' "$1/effect.json"; }
