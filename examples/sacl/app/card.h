/* SPDX-License-Identifier: GPL-2.0-only
 *
 * card.h - SACL as a sound card: a node in audiod's graph (the devkit's
 * docs/sound.md), by libsound. Other programs, recorders and the user link
 * it by its name, SACL:
 *
 *   inputs    0 left, 1 right
 *   outputs   0 left, 1 right: through the pedals     2 left, 3 right: as it came in
 *
 * All calls from one thread at a time.
 */
#ifndef SACL_CARD_H
#define SACL_CARD_H

#include <stdint.h>

#define CARD_RATE 48000

enum card_from { CARD_PROGRAMS, CARD_MICROPHONE, CARD_LINKS };      /* ..._LINKS: only what the user links to it */

/* Left, right, left...: what came in, to be what goes out. On a thread of
   libsound's, and soon: a block is 5 ms. */
typedef void (*card_work)(float *frames, uint32_t count);

/* 0, or why not. heard: it goes to the speakers, and what programs play no
   longer goes there past it. `delay`: frames `work` holds the sound back. */
const char *card_open(enum card_from, int heard, uint32_t delay, card_work);
/* Afterwards `work` runs no more, and what programs play is heard again. */
void card_close(void);
/* About once a second: a new audiod gets the card again. 0, or what there is
   to say. */
const char *card_keep(void);

/* Sound that leaves by itself, heard on the speakers: a node of its own. (A
   stream would be among what programs play, and so come in again.) */
struct card_channel;
struct card_channel *card_channel_new(const char *name, const char **why);
/* 0: audiod has ended, and the channel with it: free it. */
int card_channel_put(struct card_channel *, const float *frames, uint32_t count);
void card_channel_free(struct card_channel *);

#endif
