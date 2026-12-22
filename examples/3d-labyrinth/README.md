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

## Build and install

    make lapp                       # labyrinth.lapp
    make run                        # the pack in the LeptOS simulator, on this PC

On LeptOS (`docs/getting-started.md`):

    sudo pkg install labyrinth.lapp
    applaunch labyrinth

Or try it without a pack: `lua main.lua`.
