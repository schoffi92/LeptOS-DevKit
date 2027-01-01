# Games

What LeptOS keeps for the player: how long each game was played, its
achievements, and where they are shown: the Games app, the couch view
for a game pad, a panel over the game on Super+G, and a toast when an
achievement unlocks. All of it is local. There are no accounts,
leaderboards or cloud saves.

Making a game, or porting one: [porting-games.md](porting-games.md).

## What a game is

A pack whose manifest says `"game": true` ([manifest.md](manifest.md)).
LeptOS GP, Doom and Gears (the OpenGL demo) are marked so, and so are the
devkit's game templates.
Install one as any pack (`pkg install`, or the App Manager), and it shows
up in the Games app.

`applaunch`, which the desktop, the Games app and the couch view start
games with, notes every time a game is played and for how long. The game
does nothing for this. A game started by hand from a terminal
(`/apps/doom/bin/doom`) is not counted.

## Achievements

A game can declare achievements ([porting-games.md](porting-games.md)):
"finish a race", "100 laps". When one unlocks, a toast appears in the
bottom-right corner of the screen, over the game, with its badge. It
stays for a few seconds and never takes the keyboard. Some achievements
are hidden: until they unlock, the Games app shows them only as "Hidden
achievement".

| Game | Achievements |
|---|---|
| LeptOS GP | 9: laps, races, a clean race, beating the ghost, every track, 100 laps... ([leptgp.md](leptgp.md)) |
| Doom | 11: the first kill, levels, an episode, secrets, every kill, par times, the chainsaw... ([third_party/doom/README.md](../third_party/doom/README.md)) |

Cheating unlocks nothing. In Doom, god mode, no clipping, any `id` cheat
typed in a level, a demo or a network game turns achievements off until the
next level.

### Notifications

The toasts come from the session's notification service, `notifyd`, which
any program can use (`gfx_notify`, [gfx_api.md](gfx_api.md)) and so can
scripts (`notify "Title" "Text"`). While the screen is locked, toasts are
hidden.

## The Games app

**Games** on the desktop (`/bin/games`):

- the list on the left: each installed game, and when it was last played;
- on the right, the game chosen: time played, how many times, when last,
  achievements unlocked (of how many), and the list of them with when each
  unlocked. Click one to see its badge and description;
- **Play** starts it (greyed out while it runs). **Full screen** opens the
  couch view;
- **Settings...** chooses the graphics effects for every game, and
  **Graphics...** for the game chosen (below).

The record updates while the window is open: quit a game and its new time
shows within a couple of seconds.

`games leptgp` opens the app with that game chosen.

## The couch view

A full-screen view for playing from across the room with a pad:
`games --couch`, **Full screen** in the Games app, or Super+G when no game
is running.

| Pad | Keys | |
|---|---|---|
| D-pad, left stick | Left, Right | choose a game |
| A | Enter, Space | play it |
| B, Back | Esc | leave |

Under the tiles: the chosen game's time played and its achievements, as
badges (grey: still locked; an empty square: hidden). The mouse works too:
click a tile to choose it, click it again to play.

While the game runs, the pad belongs to it: the couch view reads the pad
only when it has the focus. When the game ends, the view is back with the
new record. Pads: [gamepads.md](gamepads.md).

## Super+G

During a game, **Super+G** shows a panel at the top of the screen, over
the game: the game, how long it has been played this time, its
achievements and the last one unlocked. The panel never takes the keyboard
from the game. It goes after six seconds, on a click, or on Super+G again.

With no game running, Super+G opens the couch view, and a second Super+G
closes it.

How it works: the display server passes Super+G to the desktop
(`WIN_HOTKEY_GAMES`), and the desktop runs `games --overlay`. That program
finds the running game, the one with a `running` file (below), and shows
the panel, or else the couch view.

## Graphics effects

A game that draws with OpenGL can show its picture through post-processing
effects ([opengl.md](opengl.md), "Post-processing"): CRT scanlines, a soft
glow, depth of field, fog, a film look, edge smoothing... **Settings...**
sets them for every game; **Graphics...** gives the chosen game its own
instead, or sets it back to the same as all games. The dialog starts from a
preset (off, retro CRT, soft glow, depth of field, fog, film, 8-bit), then
each effect can be ticked and its value set, with a preview of a small
scene and the chain as text below it.

When applaunch starts a game it gives it the chain as `LEPTOS_GL_POST`
(unless that is set already, which wins), and libGL applies it to every
GL context the game makes. A game that does not draw with GL (Doom,
LeptOS GP) is not changed. In C: `lgame_post(name, buf, size)` reads the
chain a game gets, `lgame_set_post(name, chain)` sets it (`NULL` name: the
default; `NULL` chain: back to the default).

## The machine

`lgame_machine_id()` is this installation's ID as a UUID
(`1b4e28ba-2fa1-41d2-883f-0016d3cca427`), from `/etc/machine-id`
([install.md](install.md)): the same across boots, different on every
machine. A game can use it for what belongs to the machine rather than the
player, such as a save that should not follow a copied home folder.
libgame never sends it anywhere.

## The record

Everything is kept in the player's home, one folder per game:

| Path | |
|---|---|
| `~/.local/share/games/<name>/sessions` | `start end` lines (Unix time), one for each time it was played |
| `~/.local/share/games/<name>/running` | `start pid` while it runs |
| `~/.local/share/games/<name>/achievements` | `id unlocked progress` lines: when it unlocked (0: not yet), and how far towards it |
| `~/.local/share/games/<name>/stats` | the game's own counters: `name value` lines |
| `~/.local/share/games/<name>/save/` | the game's saves |
| `~/.local/share/games/<name>/lock` | empty: locked while the game writes its record, so two copies of it do not undo each other's |
| `~/.local/share/games/<name>/post` | the game's own graphics effects, one line (empty: none); without it, the default |
| `~/.config/games/post` | the graphics effects for every game, one line |

To start a game's record again, delete its folder. Each user has their own
record. Copying the folder to another LeptOS machine moves it.

## Files

| File | |
|---|---|
| `/bin/games` | the Games app, the couch view (`--couch`) and the Super+G panel (`--overlay`): `src/user/apps/games/` |
| `/bin/applaunch` | starts games, gives them `LEPTOS_GL_POST`, and writes `sessions` and `running` |
| `/lib/libgame.so.1` | achievements, stats and saves for games (`<lgame.h>`), and Lua's `require "game"` |
| `/bin/notifyd`, `/bin/notify` | the notification service and its command |
| `/usr/share/locale/*/LC_MESSAGES/games.mo` | the app's translations (hu, de, fr) |
