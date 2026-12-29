/* SPDX-License-Identifier: GPL-2.0-only
 *
 * player.h - the board, heard: a sound file (or silence) goes through it
 * to audiod, on a thread of its own. Another thread does what the board
 * needs every 50 ms, also while a dialog keeps the window waiting.
 *
 * All calls into the board, but for sacl_board_process(), are to be between
 * player_lock() and player_unlock(): neither while a dialog is open.
 */
#ifndef SACL_PLAYER_H
#define SACL_PLAYER_H

#include "board.h"

#define PLAYER_RATE    48000
#define PLAYER_SECONDS 300              /* of a file, at most */

enum player_sound { PLAYER_STOPPED, PLAYER_PLAYING, PLAYER_NO_AUDIOD };

struct sacl_board *player_start(struct sacl_shelf *);   /* 0: it cannot */
void player_end(void);
void player_lock(void);
void player_unlock(void);

const char *player_load(const char *path);      /* 0, or why not */
int player_was_cut(void);                       /* only its start was taken */
void player_play(int on);
void player_repeat(int on);
enum player_sound player_state(void);
void player_place(float *at, float *length);    /* seconds */
float player_peak(void);                        /* the loudest since the last call; over 1 is cut off */

/* What the board had to say; 0: nothing new. */
int player_words(char *out, size_t size);

#endif
