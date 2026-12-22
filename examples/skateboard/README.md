# Skateboard

A one-level skateboard game for LeptOS, in Lua. Ride the park from the
start to the finish flag in 90 seconds. Ollie the cones and the curb,
grind the rails, jump the gaps and land tricks for points.

The tricks in one jump (or one run of rails) make a combo. Its points are
multiplied by the number of tricks in it (at most 10), and you keep them
only if you land cleanly; a combo still going when the run ends does not
count. A bad landing (crooked, mid-kickflip, into a wall, into a gap) is
a bail: the combo is lost and the ride goes on from the last checkpoint
flag, with the cones after it standing again. Rolling slowly into a wall
(the curb) bounces you back off it; hitting it fast is a bail. Coins are
50 points each, and every second left at the finish is 25 more.

| Key | Game pad | |
|---|---|---|
| Right / D | stick or D-pad right | push |
| Left / A | stick or D-pad left | brake |
| Space / Up / W | A | ollie; jump off a rail |
| Z | X | kickflip (on the ground or a rail: ollie or jump off, and kickflip) |
| X | B | shove-it (on the ground or a rail: ollie or jump off, and shove-it) |
| C, held in the air | Y or a trigger, held | grab |
| Left / Right in the air | stick or D-pad in the air | turn anticlockwise / clockwise: a backflip / frontflip riding right. A direction already held for pushing turns only after you press it again |
| Enter or Space, at the end | Start or A | ride again (after a second, so the results stay up) |
| R | Back | start the run again |
| P | Start | pause; the game also pauses when its window loses the focus |
| Esc | | quit |

The keys and a pad work together. The pad is the first one in the
standard layout (`gfx.pads`, gfx 1.8; devkit `docs/gamepads.md`); it
rumbles at a bail and at a combo of 1000 or more.

| Trick | Points |
|---|---|
| Ollie | 25 |
| Shove-it | 120 |
| Kickflip | 150 |
| Grab | 100, plus 300 a second held; held at least 0.15 s, one a jump |
| 50-50 Grind | 100, plus 300 a second on the rail |
| Backflip / Frontflip | 600 each; a double scores 1600 |
| Big Air (more than 1.3 s in the air) | 200 |

Ratings at the finish: Rookie, Amateur (8000 points), Pro (20000).

## Achievements

The pack is a game (`"game": true` in `manifest.json`): the Games app
lists it, and LeptOS records how long it is played. Its achievements are
declared in `achievements.json`; a toast shows each one as it unlocks.

| Achievement | |
|---|---|
| Rail rider | land a 50-50 grind |
| Head over heels | land a backflip or a frontflip |
| Big combo | land a combo worth 2000 points or more |
| Coin collector | take every coin in one run |
| Made it | reach the finish flag |
| Clean run | reach the finish without a bail |
| Speedster | reach the finish in 40 seconds or less |
| Amateur | finish with 8000 points or more |
| Pro | finish with 20000 points or more |
| Trickster | land a hundred tricks in all (a bar in the Games app) |
| (hidden) | something silly, to find for yourself |

The game also keeps stats for the player: `runs`, `finishes`, `tricks`,
`best_score` and `best_time` (in hundredths of a second); the results
panel says "New best!" when a score or a time beats the record.

## How it works

Everything is drawn with the `gfx` module's 2D calls: `fill`, `ellipse`,
`trapezoid` and `text` (devkit `lua/lua_api.md`). The pad is read once a
frame with `gfx.pads` and `gfx.pad`, and shaken with `gfx.rumble`.

- **The park** is a height field: one ground height every 4 pixels, laid
  out by a small builder (`flat`, `slope`, `kicker`, `dip`, `stairs`,
  `pit`, ...). Cones, rails, coins and checkpoints are placed relative to
  the builder's cursor. A piece's length is rounded down to a multiple
  of 4, so give lengths that are multiples of 4 where things must line
  up (the stairs and their handrail). Change the level by editing the
  list under "The park" in `main.lua`.
- **The physics:** on the ground, the slope speeds the skater up or slows
  them down. The skater leaves the ground where it drops more than 2
  pixels below the slope being ridden in one step: at a lip, a stair or
  a gap, so kickers and edges launch with no special case, while smooth
  crests keep the board on them. In the air, gravity and the player's
  turning act. Every speed is bounded, and each frame is split into
  steps of 3 pixels or less, so nothing passes through a rail or a wall.
- **The skater** is a jointed stick figure, posed by state (pushing,
  crouched, grabbing, grinding, bailing). It is turned by its angle and
  drawn as thick lines of small squares.
- **The background** has three layers that scroll at different speeds
  for depth: clouds, the city and the hills.
- **Achievements** come from `require "game"` (libgame; devkit
  `docs/porting-games.md`), loaded with `pcall`: run outside its pack,
  `game.init()` fails and the game plays the same without them. Each is
  unlocked where its moment happens (`game.unlock` when a combo lands,
  at the finish), never every frame, and only while the run is on.
  Trickster is a goal: `game.progress("tricks100", game.add_stat("tricks", n))`.
  The best score and time are `game.max_stat` and `game.min_stat`, which
  say whether the new one is a record.

## Build and install

    make lapp                       # skateboard.lapp
    make run                        # the pack in the LeptOS simulator, on this PC

On LeptOS (`docs/getting-started.md`):

    sudo pkg install skateboard.lapp
    applaunch skateboard

Or try it without a pack: `lua main.lua` (without achievements).
