/* SPDX-License-Identifier: GPL-2.0-only
 *
 * board.h - a pedalboard that runs: the pedals in their order, the cables
 * between them, and what README.md says a board keeps to.
 *
 * Two threads at most. One calls sacl_board_process() and nothing else, and
 * never waits longer than for one block of the board, or a setting. The
 * other calls all the rest, and sacl_board_tidy() at least every 50 ms.
 * They may be the same.
 *
 * Functions that can fail give 0, or in words why not; then nothing has
 * changed.
 */
#ifndef SACL_BOARD_H
#define SACL_BOARD_H

#include <stdint.h>
#include "guard.h"
#include "shelf.h"

#define SACL_BOARD_MOST 32      /* pedals */

struct sacl_board;

/* What the board tells, from the thread that does "the rest". Each may be 0. */
struct sacl_board_to {
    void *user;
    /* Something was left out, or went wrong: "eq: no such setting: eq.hz99". */
    void (*say)(void *user, const char *words);
    /* Sound that pedal `id` sends to a channel of its own. count 0: it
       closes. Files are written by the board itself. */
    void (*channel)(void *user, const char *id, const char *name, const float *frames, uint32_t count);
};

struct sacl_board *sacl_board_new(struct sacl_shelf *, uint32_t rate, uint32_t channels, const struct sacl_board_to *);
/* Files being written are completed. */
void sacl_board_free(struct sacl_board *);

/* A .saclboard file's words, in and out. Opening one ends the board that
   was there. sacl_board_text(): free() it; 0: no memory. */
const char *sacl_board_open(struct sacl_board *, const char *text, size_t size);
char *sacl_board_text(struct sacl_board *);

/* The sound, changed in place: interleaved, any count. */
void sacl_board_process(struct sacl_board *, float *frames, uint32_t count);

void sacl_board_tidy(struct sacl_board *);

/* Changes. The sound fades out and in for these, 5 ms each. */
/* `own`: its name on the board; 0: made from the pedal's. at: its place, 0
   the first. */
const char *sacl_board_add(struct sacl_board *, const char *pedal, const char *own, uint32_t at);
const char *sacl_board_remove(struct sacl_board *, const char *id);
const char *sacl_board_move(struct sacl_board *, const char *id, uint32_t to);
const char *sacl_board_switch(struct sacl_board *, const char *id, int on);
/* from: "PEDAL", "PEDAL:2", "input"; 0: nothing. */
const char *sacl_board_cable(struct sacl_board *, const char *id, uint32_t input, const char *from);

/* Settings: what is "CHAIN.PARAMETER", value a number, a choice's name,
   words, or the path of a sound file to load. */
const char *sacl_board_set(struct sacl_board *, const char *id, const char *what, const char *value);
/* What an effect has to save, as a WAV file. */
const char *sacl_board_save(struct sacl_board *, const char *id, const char *what, const char *path);

/* To show it. */
struct sacl_board_pedal {
    const char *id, *name;              /* its name on the board; the pedal's id */
    const struct sacl_pedal *pedal;     /* 0: it is not installed */
    int on;
    enum sacl_fault fault;              /* it was muted, and stays so until... */
    float load;                         /* part of the time there is that it needs */
};
uint32_t sacl_board_count(struct sacl_board *);
int sacl_board_look(struct sacl_board *, uint32_t at, struct sacl_board_pedal *);
int sacl_board_get(struct sacl_board *, const char *id, const char *what, float *value);
void sacl_board_revive(struct sacl_board *, const char *id);    /* ...this */

/* 1: mute a pedal that is too slow, for a board that is heard live. */
void sacl_board_watch(struct sacl_board *, int on);

/* In frames, like an effect's. */
uint32_t sacl_board_latency(struct sacl_board *);
uint32_t sacl_board_tail(struct sacl_board *);

#endif
