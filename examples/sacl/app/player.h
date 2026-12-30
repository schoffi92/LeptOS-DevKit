/* SPDX-License-Identifier: GPL-2.0-only
 *
 * player.h - the board, heard: a sound file (or silence) goes through it
 * to audiod, on a thread of its own; or SACL is a sound card, and what comes
 * in there goes through it, and the file with it. Another thread does what
 * the board needs every 50 ms, also while a dialog keeps the window waiting.
 *
 * All calls into the board, but for sacl_board_process(), are to be between
 * player_lock() and player_unlock(): neither while a dialog is open.
 */
#ifndef SACL_PLAYER_H
#define SACL_PLAYER_H

#include "board.h"
#include "card.h"
#include "protect.h"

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
float player_peak(void);                        /* the loudest that went out since the last call; over 1 is cut off */

/* SACL as a sound card (card.h), or, with 0, no longer. 0, or why not. */
struct player_card { enum card_from from; int heard; };
const char *player_card(const struct player_card *);

/* The volume and the protection, for all that goes to audiod: the board's sound
   and what its pedals send there. At first SACL_OUTPUT_FIRST. */
void player_output(const struct sacl_output *);
float player_held(void);                        /* dB it was turned down since the last call */

/* What the board had to say; 0: nothing new. */
int player_words(char *out, size_t size);

#endif
