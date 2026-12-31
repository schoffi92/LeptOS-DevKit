/* SPDX-License-Identifier: GPL-2.0-only
 *
 * midi_in.h - what comes from the MIDI devices, all that there are, goes to
 * the board's links (board.h), on a thread for each. A device put in later
 * is found within a second.
 */
#ifndef SACL_MIDI_IN_H
#define SACL_MIDI_IN_H

#include "board.h"

/* After player_start(), and midi_in_end() before player_end(). 0: it cannot. */
int midi_in_start(struct sacl_board *);
void midi_in_end(void);

/* 1: the next knob or key is not for the board, but for midi_in_learnt(),
   once. One learnt just before counts only when it has rested for a while:
   it may still be turning. */
void midi_in_learn(int on);
int midi_in_learnt(struct sacl_link *);     /* 1: something was; not between player_lock()s */

/* The devices' names, with commas. How many. */
int midi_in_names(char *out, size_t size);

#endif
