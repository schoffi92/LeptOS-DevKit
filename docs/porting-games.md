# Making and porting games

What LeptOS gives a game, and how to use it from C or Lua: a window, the
keyboard and game pads, sound, then the gaming layer: the time played,
achievements, stats and saves. The player's side (the Games app, the couch
view) is in [games.md](games.md).

| For | In C | In Lua |
|---|---|---|
| a window, drawing, keys | SDL 2 ([sdl2.md](sdl2.md)) or libgfx ([gfx_api.md](gfx_api.md)) | `gfx` ([lua_api.md](lua_api.md)) |
| 3D | OpenGL 1.1 in an SDL window ([opengl.md](opengl.md)) | none |
| game pads | SDL's game controllers, or libgfx's pads ([gamepads.md](gamepads.md)) | `gfx.pads`, `gfx.pad`, `gfx.rumble` |
| sound | SDL audio, or libgfx's ([sound](gfx_api.md)) | `audio` |
| achievements, stats, saves | libgame, `<lgame.h>` (below) | `require "game"` |
| a message on the screen | `gfx_notify` ([gfx_api.md](gfx_api.md)) | `gfx.notify` |

## Start from a template

The devkit has a game to start from in each language: catch the falling
stars, with keys or a pad, with three achievements, a best score and a
save file.

    bin/lapp-new c-game stars "Star Catcher"      # C: SDL 2 and libgame
    bin/lapp-new lua-game stars2 "Star Catcher"   # Lua: gfx and require "game"

`make lapp` makes the pack; on LeptOS, `pkg install stars.lapp`, then
play it from the desktop or the Games app.

## A game in its pack

A pack becomes a game with one line in its manifest ([manifest.md](manifest.md)):

```json
"game": true,
"achievements": "share/stars/achievements.json",
```

- `game`: the Games app lists it, and `applaunch` records each time it is
  played and for how long, by itself: the game does nothing for it.
- `achievements`: where in the pack its achievements are declared (below).

When `applaunch` starts an app, it tells it which one it is in its
environment: `LEPT_APP` (the pack's name) and `LEPT_APP_DIR` (where the
pack is mounted, as `/apps/stars`). A game finds its data files under
`LEPT_APP_DIR`, and libgame finds the game from `LEPT_APP`.

## Achievements

Declared in a JSON file in the pack:

```json
{
  "achievements": [
    { "id": "first_win", "icon": "share/stars/badges/first_win.png",
      "title": "First win", "title[de]": "Erster Sieg",
      "description": "Win a game.", "description[de]": "Gewinne ein Spiel." },
    { "id": "hundred", "title": "Stargazer", "description": "Catch a hundred stars.",
      "goal": 100 },
    { "id": "secret", "title": "Found it", "description": "Look behind the waterfall.",
      "hidden": true }
  ]
}
```

| Field | |
|---|---|
| `id` | what the game calls it by: letters, digits, `_`, `.`, `-`, at most 63. Never change one once it is out: players' records keep it |
| `title`, `description` | what the player sees; `title[xx]`, `description[xx]` in the language `xx` (`hu`, `de`, `fr`, ...), else the plain ones |
| `icon` | a picture in the pack (PNG; 64 x 64 looks best): on the toast and in the Games app. Optional |
| `goal` | an achievement with progress: the game reports how far it is (`lgame_progress`), it unlocks at the goal, and the Games app shows the bar |
| `hidden` | the Games app keeps its description secret until it is unlocked |

When one is unlocked, the player sees a toast at the bottom right of the
screen (the notification service, `notifyd`): the game's title,
"Achievement unlocked", the achievement and its icon. It happens once: a
second unlock of the same one does nothing.

## libgame (C)

`#include <lgame.h>`; `leptos-cc` links libgame by itself (`-lgame` is accepted;
pkg-config: `leptos-game`).

```c
#include <lgame.h>

int achievements = lgame_init(NULL) == 0;   /* which game: LEPT_APP */
...
if (achievements) {
    lgame_unlock("first_win");
    lgame_progress("hundred", (int)lgame_stat_add("stars", 1));
    if (lgame_stat_max("best", score))
        show_new_best();
}
```

| Function | |
|---|---|
| `lgame_init(name)` | which game, by the pack's name; `NULL`: `LEPT_APP`. 0, or -1 when there is no such pack (the game was run by hand): then play on without achievements |
| `lgame_unlock(id)` | 1 if unlocked now (the toast shows), 0 if it already was, -1 if there is no such id |
| `lgame_progress(id, n)` | how far towards the goal (kept if more than before); unlocks at the goal. Same results |
| `lgame_unlocked(id)` | 1, 0, or -1 |
| `lgame_reset(id)` | back to locked (all of them for `NULL`): for testing, or a "reset" button |
| `lgame_stat(name)` | a stat: a named number kept between runs (64 bits; never set: 0) |
| `lgame_stat_set`, `lgame_stat_add` | set one; add to one (returns the new value) |
| `lgame_stat_max`, `lgame_stat_min` | keep the larger (a score) or the smaller (a time): 1 if it is a new best |
| `lgame_save_dir()`, `lgame_save_path(file)` | the player's folder for this game's saves, made if missing, and a file in it |

The rest of `<lgame.h>` reads any game's record (`lgame_open`,
`lgame_get`, `lgame_time_played`, ...): it is what the Games app uses.

Every change is written at once (to a new file renamed over the old):
a game that crashes keeps what it got. A stat that changes every frame
is better added up and written at the end of a level.

## Lua

`require "game"`, the same calls: `game.init`, `game.unlock`,
`game.progress`, `game.add_stat`, `game.max_stat`, `game.save_path`, ...
([lua_api.md](lua_api.md)). Ask for it in the manifest's `lua` block
(`"game": "1.0"`), and load it with `pcall` to run without it too:

```lua
local game
do
  local ok, g = pcall(require, "game")
  if ok and g.init() then game = g end
end
...
if game then game.unlock("first_win") end
```

## Where it is kept

The player's own record, in their home:

| Path | |
|---|---|
| `~/.local/share/games/<name>/achievements` | `id unlocked progress` lines: the time unlocked (Unix time) or 0 |
| `~/.local/share/games/<name>/stats` | `name value` lines |
| `~/.local/share/games/<name>/sessions` | `start end` lines, one each time it was played (`applaunch`) |
| `~/.local/share/games/<name>/running` | `start pid` while it runs |
| `~/.local/share/games/<name>/save/` | the game's own files (`lgame_save_dir`) |

## Porting a game

A game written for SDL 2 usually builds as it is:

1. Build it with `leptos-cc`, or CMake with the devkit's toolchain file
   ([libraries.md](libraries.md)). Its libraries: SDL 2, zlib, libpng,
   FreeType, OpenGL 1.1 and the rest of `/lib` are there.
2. Put its data in the pack (`share/<name>/...`) and point the game at
   `$LEPT_APP_DIR/share/<name>`: an argument in the manifest's `entry`
   (`"args": ["-data", "${pack}/share/<name>"]`) or `getenv`.
3. The pack is read-only: saves and settings go in the player's home,
   in `lgame_save_dir()` (or `~/.config/<name>` for settings).
4. Mark it a game (`"game": true`) and add achievements: where the game
   already has the moment (a level won, a boss killed), call
   `lgame_unlock`.

### Achievements without changing the game

A game whose sources should stay as they are can still have achievements:
the glue that runs it watches its state. LeptOS's Doom does this: the
engine (doomgeneric) is not changed; `src/user/apps/doom/achieve.c` looks
at the engine's globals once a frame, from the platform code the engine
calls (`DG_DrawFrame`), and reports what changed:

```c
void achieve_tick(void)                 /* once a frame */
{
    if (last_state == GS_LEVEL && gamestate == GS_INTERMISSION)
        level_finished();               /* lgame_unlock(...) */
    if (players[consoleplayer].killcount > last_kills)
        lgame_stat_add("kills", ...);
    last_state = gamestate;
    ...
}
```

Count only real play: not the attract mode's demos (Doom's
`demoplayback`), and not with cheats on.

## Testing

- Run outside its pack (by hand, from a build folder), `lgame_init` fails
  and the game plays without achievements. To test them by hand, name
  the pack: `env LEPT_APP=stars LEPT_APP_DIR=/apps/stars ./stars`.
- `lgame_reset(NULL)` (or deleting `~/.local/share/games/<name>`) starts
  over.
- A Lua game runs in the simulator (`make run`), toasts and all.
- `notify "title" "text"` shows a toast from a shell, to see one.
