#pragma once

/*
 * lgame.h - libgame: achievements, stats, saves and time played for LeptOS
 * games (docs/games.md).
 *
 *   lgame_init(NULL);                       which game: from applaunch
 *   lgame_unlock("first_win");              a toast: "Achievement unlocked"
 *   lgame_progress("hundred_laps", laps);   unlocks at its goal
 *   lgame_stat_add("laps", 1);
 *   fopen(lgame_save_path("slot1.sav"), "wb");
 *
 * A game declares its achievements in its pack: the manifest's
 * "achievements" names a JSON file in the pack (docs/games.md has its
 * form). What the player has done is theirs, in
 * ~/.local/share/games/<name>/: "achievements" and "stats" (text, written
 * at each change), "save/" for the game's own files, and "sessions", the
 * time played, which applaunch records for every pack marked "game".
 *
 * Everything is local: no accounts, nothing leaves the machine. Calls
 * before lgame_init, or for a game without achievements, do nothing and
 * fail quietly, so a game runs the same without libgame's data.
 */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LGAME_VERSION "1.0"

/* ---- The game that is running ------------------------------------------- */

/* Which game this is: `name` is its pack's name, or NULL for LEPT_APP
   (applaunch sets it, with LEPT_APP_DIR, where the pack is). Reads the
   pack's achievements and the player's progress. 0, or -1 if the name is
   not known (started some other way: pass the name then). Again: no-op. */
int lgame_init(const char *name);

/* Its name ("" before lgame_init). */
const char *lgame_name(void);

/* Achievements. An id is the pack's ("first_win").
   lgame_unlock: 1 if it is unlocked now (the player sees a toast), 0 if it
   already was, -1 if there is no such achievement.
   lgame_progress: how far towards a goal (the achievement's "goal": laps,
   coins...): kept if more than before; at the goal it unlocks. Same
   results as lgame_unlock (0 while short of the goal). */
int lgame_unlock(const char *id);
int lgame_progress(const char *id, int value);
int lgame_unlocked(const char *id);              /* 1, 0, or -1: no such */

/* Back to locked, no progress (all of them for NULL): for testing a game,
   or a "reset my achievements" button. 0, or -1. */
int lgame_reset(const char *id);

/* Stats: the player's named numbers (laps, wins, best time), kept between
   runs. A stat never set is 0. Names: letters, digits, '_', '.', '-';
   at most 63 characters. */
long long lgame_stat(const char *name);
int lgame_stat_set(const char *name, long long value);         /* 0, or -1 */
long long lgame_stat_add(const char *name, long long delta);   /* the new value */
/* Keep the larger (best score) or the smaller (best time; a stat never
   set counts as none): 1 if value is a new best, else 0. */
int lgame_stat_max(const char *name, long long value);
int lgame_stat_min(const char *name, long long value);

/* The player's folder for this game's saves (~/.local/share/games/<name>/
   save, made if missing), or "" before lgame_init. lgame_save_path gives
   a file in it (in a buffer of libgame's, valid until the next call). */
const char *lgame_save_dir(void);
const char *lgame_save_path(const char *file);

/* ---- Any game's record (the Games app) ----------------------------------- */

typedef struct LGame LGame;

typedef struct LGameAchievement {
    const char *id;
    const char *title;              /* in the user's language, if the pack has it */
    const char *description;
    const char *icon;               /* the image's full path, or "" */
    int hidden;                     /* not described until it is unlocked */
    int goal;                       /* 0: no progress, just unlocked */
    int progress;                   /* towards goal */
    long long unlocked;             /* when (Unix seconds), or 0: still locked */
} LGameAchievement;

/* The record of game `name` for this user: its achievements and the time
   played. NULL if no such game is installed. lgame_init's own is
   lgame_current(). */
LGame *lgame_open(const char *name);
void lgame_close(LGame *g);
LGame *lgame_current(void);

const char *lgame_title(LGame *g);              /* the manifest's, translated */
int lgame_count(LGame *g);                      /* achievements */
int lgame_unlocked_count(LGame *g);
int lgame_get(LGame *g, int i, LGameAchievement *out);    /* 0, or -1 past the end */

/* Time played, from the sessions applaunch records: the total in seconds,
   how many times, the last time it ended (Unix seconds, 0: never), and
   whether it is running now (its "running" file names a live process). */
long long lgame_time_played(LGame *g);
int lgame_times_played(LGame *g);
long long lgame_last_played(LGame *g);
int lgame_running(LGame *g, long long *since);

/* ---- Post-processing ----------------------------------------------------- */

/* The chain of effects (docs/opengl.md, "Post-processing") a game's GL
   picture goes through: applaunch gives it to each game it starts as
   LEPTOS_GL_POST, unless that is already set. The default for every game
   is ~/.config/games/post; a game may have its own instead,
   ~/.local/share/games/<name>/post (an empty one: no effects). Each file
   is the chain on one line. libgame does not check a chain: libGL does,
   and refuses one it does not take (the game then runs without).

   lgame_post: the chain for game `name` into out; 1 if it is the game's
   own, 0 if it is the default (or NULL name: the default itself; "" if
   none). lgame_set_post: the game's own chain, or with NULL, back to the
   default; a NULL name sets the default. 0, or -1. */
int lgame_post(const char *name, char *out, size_t size);
int lgame_set_post(const char *name, const char *chain);

/* ---- The machine --------------------------------------------------------- */

/* This installation's ID as a UUID, "1b4e28ba-2fa1-41d2-883f-0016d3cca427":
   from /etc/machine-id, written once (init at the first boot, or the
   installer), so it stays the same across boots and is different on every
   machine. For a game that keeps something per machine (a save that should
   not follow a copied home, say). Local only: libgame sends it nowhere.
   "" if there is none. */
const char *lgame_machine_id(void);

#ifdef __cplusplus
}
#endif
