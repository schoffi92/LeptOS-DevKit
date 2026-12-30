# Chess Teacher

A chess app for LeptOS that teaches five famous openings and the most common
endings, remembers what you got wrong, and plays against you. It is also an
example of a larger Lua app: with a module in C that it can do without, and
with SQLite only if it is there.

```sh
make lapp                                   # chess.lapp (on Linux or WSL)
make run                                    # try it in the simulator
make DEVKIT= HOSTCC=cc lapp                 # the pack, made on LeptOS (needs make)
sudo pkg install chess.lapp                 # on LeptOS
sudo pkg install lsqlite.lapp               # if you like: ports/sqlite makes it
```

## What it teaches

| Openings | Lines |
|---|---|
| King's Gambit | Kieseritzky, Modern Defence, declined with 2...Bc5, Falkbeer; the trap 3.fxe5 |
| Queen's Gambit | declined (Tartakower), accepted, Slav; two traps |
| Vienna | Vienna Gambit, accepted, 3.g3, 3.Bc4; the trap 3...Nxe4 |
| Italian | Giuoco Piano, 5.d4, Evans Gambit, Two Knights; the Fried Liver |
| Dragon (Sicilian) | Yugoslav Attack with 9.Bc4 and 9.O-O-O, Classical, Levenfish; the trap 6...Ng4 |

Endings: mate with two rooks, with the queen, with one rook; king and pawn
against king (opposition, the rule of the square, winning and holding);
rook endings (Lucena, Philidor).

- **Watch** a line with comments, arrows and marked squares; **practise** it,
  with an explanation for a wrong move and hints; then take the **test**.
- **Your turn:** play an ending out against the computer. A move that gives
  the win or the draw away is explained and taken back.
- **Reviews:** a position you got wrong comes back the same day, then after
  1, 3, 7, 16, 35 and 90 days, as long as you know it.
- **Play the computer** at five levels, with one of the openings if you like.
  Afterwards it shows your three biggest mistakes, and you can put them among
  your reviews.

Move by clicking or dragging. With the keyboard: Tab to the board, arrows,
Enter to pick a piece up and put it down; Esc goes back.

## With and without

| | If it is there | If not |
|---|---|---|
| `chesscore` (in this pack, C) | a much stronger opponent, and a window that stays alive while it thinks | `src/engine_lua.lua`: the same evaluation, far slower and weaker. The simulator loads no C modules, so it uses this one |
| `lsqlite` (a pack of its own) | `~/.local/share/chess/progress.db`: every answer with its time | `progress.lua` beside it: totals, reviews, games |

Both are loaded with `pcall(require, ...)`, and neither is named in the
manifest's `"lua": { "modules" }`, which would ask for it at every start.
When `lsqlite` is installed later, the file is taken over once and kept as
`progress.lua.imported`. The way back is not there: without `lsqlite` the
app starts a new file, and the database waits.

## How it is made

`main.lua` lists the parts. Some things worth copying:

- **Threads for stack.** A LeptOS program may have as little as 16 KiB of
  stack. The search in `csrc/chesscore.c` and SQLite in
  `ports/sqlite/lsqlite.c` work in threads with 512 KiB.
- **Perfect endings.** `tools/mktables.c` solves every position of king and
  queen, rook or pawn against king when the pack is built
  (`assets/endings.bin`, 350 KB). That is how the app knows that a move gives
  the win away.
- **No drawing in the lessons.** `src/trainer.lua`, `freegame.lua` and
  `store.lua` know nothing of the window, so tests can use them.
- LeptOS's text drawing leaves out the chess symbols, so the pieces are
  pictures (`tools/make_pieces.py`).

A lesson is a file in `src/lessons/`, described at the top of
`src/lessons.lua`; add it to `FILES` there and to `manifest.json`. The tests
then check it: legal moves, checks and mates as claimed, no win given away.

## Tests

- `make test`: the unit tests in the simulator; the app itself used with
  mouse and keyboard (`tests/ui/`, pictures in `build/shots`); and on this
  machine with the C modules (`tests/run_host_tests.sh`): move counts against
  the published ones, the C and the Lua rules against each other in
  thousands of positions, the openings against the engine.
- `tests/leptos/run.sh`: the same tests with the very `chesscore.so` and
  `lsqlite.so` for LeptOS, on LeptOS's C library and Lua, with a 16 KiB
  stack.

On LeptOS itself (in VirtualBox) it builds with TinyCC, installs, and passes
its unit tests, with `chesscore` too. Not tried there yet: `lsqlite`.
