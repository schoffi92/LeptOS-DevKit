# Sudoku

Sudoku for LeptOS, in Lua. Every game is a new puzzle, made on the spot,
with exactly one solution that can be reasoned out: none needs guessing.

| Level | Grid | Numbers given | What it takes |
|---|---|---|---|
| Mini | 6 x 6, boxes 2 rows high and 3 columns wide | 12 to 16 | a few minutes |
| Easy | 9 x 9 | 36 to 40 | looking at one box, row or column at a time |
| Medium | 9 x 9 | 28 to 32 | rows, columns and boxes together |
| Hard | 9 x 9 | at most 30 | locked digits, pairs, triples, X-wings |

- **Notes** in the cells, by hand or all at once; writing a digit tidies
  them away from its row, column and box.
- **Hints** say what comes next and why, and light up the row, column or box
  where it can be seen; asking again writes it.
- **Undo and redo**, back to the start.
- **The game is kept**: leave at any time, and *Continue* goes on. It pauses,
  with the grid hidden, when its window loses the focus.
- **A scoreboard** for each level (the ten best), **statistics**, and 15
  **achievements**, two of them secret; those also show in the Games app.
- Four sets of colours, sounds, English, German, French and Hungarian.

| Key | Game pad | |
|---|---|---|
| Arrows, mouse | stick or D-pad | choose a cell |
| 1 to 9, or the number block | LB, RB choose a digit, A writes it | write it; the same digit again takes it away |
| Shift + digit; right click for the last digit | X | a note |
| N | | every digit is a note, until N again |
| A | | all the notes that the rules allow |
| Backspace, Delete, 0 | B | empty the cell |
| Z or U, Y or R (also with Ctrl) | Back (undo) | undo, redo |
| H | Y | a hint; again, or Enter (A): write it |
| Tab, Shift+Tab | | the next empty cell, the one before |
| P | Start | pause |
| Esc | | the menu; there: quit |

## Points

A level gives 300, 1000, 2000 or 4000 points, and up to as many again for
being quick: all of them at 0:00, none from 3, 10, 20 or 40 minutes on. A
mistake costs a twentieth of the level's points and a hint a tenth; a tenth
is left in any case. With more than 5 hints a puzzle is practice: no points,
no achievements.

Wrong digits are shown at once. With *Show mistakes at once* off, the game
says nothing until the grid is full, and only then counts a mistake.

## Building

```sh
make lapp    # sudoku.lapp, for pkg install
make test    # tests/*.lua in the LeptOS simulator
make run     # the game in the simulator
```

On LeptOS itself: `make DEVKIT= lapp`.

## The files

`main.lua` has the window, the input and what is kept; `src/screens.lua`
draws the screens. The rules know nothing of either, and are tested alone:
`src/grid.lua` (the rules, the solver), `src/logic.lua` (solving step by
step as a person does, which grades puzzles and gives the hints),
`src/maker.lua` (new puzzles), `src/round.lua` (one puzzle being played, and
its save), `src/scores.lua` and `src/goals.lua`.

The unfinished puzzle and the scoreboard are in the game's save folder
(`~/.local/share/games/sudoku/save/`), the settings in `~/.config/sudoku/`.
`tools/make_badges.py` draws the achievements' badges.
