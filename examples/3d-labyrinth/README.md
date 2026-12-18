# Labyrinth

A 3D labyrinth for LeptOS, in Lua. Walk the maze and find the green orb:
finding it ends the game. Enter then starts a bigger labyrinth.

The `gfx` module draws in 2D only, so the view is a raycaster: one ray per
two screen columns, each wall a vertical strip drawn with `w:fill`. The
maze is new every game (depth-first carving with a few loops), and the orb
waits at the spot farthest from the start. It lights the walls around it
green, so a green glow means it is close.

| Key | |
|---|---|
| W / S, Up / Down | walk |
| A / D | strafe |
| Q / E, Left / Right, drag with the left button | turn |
| Shift | run |
| M | the map of what you have seen |
| Enter | the next labyrinth, once the orb is found |
| Esc | quit |

## Build and install

    make lapp                       # labyrinth.lapp

On LeptOS (`docs/getting-started.md`):

    sudo pkg install labyrinth.lapp
    applaunch labyrinth

Or try it without a pack: `lua main.lua`.
