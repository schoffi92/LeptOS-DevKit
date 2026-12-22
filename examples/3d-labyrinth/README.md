# Labyrinth

A 3D labyrinth for LeptOS, in Lua. Walk the maze and find the green orb:
finding it ends the level, and Enter, Space or a pad's A starts a bigger
labyrinth (they stop growing at level 10). It plays with the keyboard,
the mouse or a game pad, and is listed in the Games app.

The `gfx` module draws in 2D only, so the view is a raycaster: one ray per
two screen columns, each wall a vertical strip drawn with `w:fill`. The
maze is new every game (depth-first carving with a few loops), and the orb
waits at the spot farthest from the start. Its light spreads along the
passages, not through walls, so green walls mean it is only a short walk
away.

| Key | |
|---|---|
| W / S, Up / Down (or the keypad's 8 / 2) | walk |
| A / D | strafe |
| Q / E, Left / Right (or the keypad's 4 / 6), drag with the left button | turn |
| Shift | run |
| M | the map of what you have seen |
| Enter, Space | the next labyrinth, once the orb is found |
| Esc | quit |

With a game pad (`gfx` 1.8, `docs/gamepads.md`):

| Pad | |
|---|---|
| left stick, D-pad up / down | walk and strafe, as far as the stick is pushed |
| right stick, D-pad left / right | turn |
| RT, LT or the left stick pressed | run |
| Back, Y | the map |
| A, Start | the next labyrinth, once the orb is found (the pad rumbles when you find it) |

## Achievements

Installed as a pack, the game has achievements, shown in the Games app
and as a toast when one unlocks (`docs/games.md`). They are declared in
`achievements.json`; an `id` never changes once the game is out, since
the players' records keep it.

| Achievement | |
|---|---|
| Into the light | find the green orb |
| Deeper | find the orb on level 5 |
| The great labyrinth | find the orb on level 10, where the labyrinths are biggest |
| By heart | find an orb without walking a step with the map on |
| Quick feet | find an orb in less than 30 seconds, on level 2 or later |
| Straight there | find an orb without a wrong turn: walk no farther than the shortest way |
| Couch explorer | find an orb playing with a game pad only |
| (hidden) | a secret, until it unlocks |
| Orb collector | find 25 orbs in all (with a progress bar) |
| Marathon | walk 1000 metres in all (with a progress bar) |

`main.lua` shows how to use the `game` module (`lua/lua_api.md`,
`docs/porting-games.md`):

- `pcall(require, "game")` and `game.init()`: when either fails (the
  script run by hand, outside its pack) `game` stays `nil`, and the game
  plays the same without achievements.
- `game.unlock(id)` when the orb is found, for each achievement earned
  then; a second unlock of the same one does nothing.
- Stats kept for the player: `orbs` and `metres` (`game.add_stat`, whose
  result goes to `game.progress` for the two with a goal), the highest
  level finished (`game.max_stat("level", ...)`) and the best time on
  level 1 (`game.min_stat("level1_ms", ...)`: true for a new best, and the
  win screen says so).
- Each call writes the player's record, so none is made every frame: the
  metres walked are added up and handed over every 10 seconds, at each
  orb and when the game quits.

## Build and install

    make lapp                       # labyrinth.lapp
    make run                        # the pack in the LeptOS simulator, on this PC

On LeptOS (`docs/getting-started.md`):

    sudo pkg install labyrinth.lapp
    applaunch labyrinth

Or try it without a pack: `lua main.lua`.
