# Skateboard

A one-level skateboard game for LeptOS, in Lua. Ride the park from the
start to the finish flag in 90 seconds. Ollie the cones and the curb,
grind the rails, jump the gaps and land tricks for points.

The tricks in one jump (or one run of rails) make a combo. Its points are
multiplied by the number of tricks in it, and you keep them only if you
land cleanly. A bad landing (crooked, mid-kickflip, into a wall, into a
gap) is a bail: the combo is lost and the ride goes on from the last
checkpoint flag. Coins are 50 points each, and every second left at the
finish is 25 more.

| Key | |
|---|---|
| Right / D | push |
| Left / A | brake |
| Space / Up / W | ollie; jump off a rail |
| Z | kickflip (on the ground: ollie and kickflip) |
| X | shove-it (on the ground: ollie and shove-it) |
| C, held in the air | grab |
| Left / Right in the air | flip backwards / forwards. A key already held for pushing turns only after you press it again |
| R | start the run again |
| P | pause |
| Esc | quit |

| Trick | Points |
|---|---|
| Ollie | 25 |
| Shove-it | 120 |
| Kickflip | 150 |
| Grab | 100, plus 300 a second held |
| 50-50 Grind | 100, plus 300 a second on the rail |
| Backflip / Frontflip | 600 each; a double scores 1600 |
| Big Air (more than 1.3 s in the air) | 200 |

## How it works

Everything is drawn with the `gfx` module's 2D calls: `fill`, `ellipse`,
`trapezoid` and `text` (devkit `lua/lua_api.md`).

- **The park** is a height field: one ground height every 4 pixels, laid
  out by a small builder (`flat`, `slope`, `kicker`, `dip`, `stairs`,
  `pit`, ...). Cones, rails, coins and checkpoints are placed relative to
  the builder's cursor. Change the level by editing the list under
  "The park" in `main.lua`.
- **The physics:** on the ground, the slope speeds the skater up or slows
  them down. The skater leaves the ground when it falls away faster than
  the board would drop by itself, so kickers and edges launch with no
  special case. In the air, gravity and the player's turning act. Each
  frame is split into steps of 3 pixels or less, so nothing passes
  through a rail or a wall.
- **The skater** is a jointed stick figure, posed by state (pushing,
  crouched, grabbing, grinding, bailing). It is turned by its angle and
  drawn as thick lines of small squares.
- **The background** has three layers that scroll at different speeds
  for depth: clouds, the city and the hills.

## Build and install

    make lapp                       # skateboard.lapp

On LeptOS (`docs/getting-started.md`):

    sudo pkg install skateboard.lapp
    applaunch skateboard

Or try it without a pack: `lua main.lua`.
