/* SPDX-License-Identifier: LGPL-2.1-only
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

/* What an input hears: a pedal's place in the row, -1 what comes into the
   board, -2 nothing. *usual: it is so by itself, not by a cable. */
int sacl_board_hears(struct sacl_board *, const char *id, uint32_t input, uint32_t *output, int *usual);

/* Settings: what is "CHAIN.PARAMETER", value a number, a choice's name,
   words, or the path of a sound file to load. */
const char *sacl_board_set(struct sacl_board *, const char *id, const char *what, const char *value);
/* What an effect has to save, as a WAV file. */
const char *sacl_board_save(struct sacl_board *, const char *id, const char *what, const char *path);

/* MIDI links: a knob, a key or a foot switch of a MIDI device turns a setting,
   or a pedal on and off. They are the board's, and kept in its file. Which
   device it is does not matter. */
#define SACL_LINKS_MOST 128
enum sacl_link_from { SACL_LINK_CONTROL, SACL_LINK_NOTE, SACL_LINK_PROGRAM, SACL_LINK_BEND };
struct sacl_link {
    enum sacl_link_from from;
    int channel, number;                /* channel: 1 to 16, 0: any; number: 0 to 127, not for a bend */
    char id[SACL_ID], what[2 * SACL_ID + 64];   /* the pedal and its setting; "": the pedal itself, on and off */
    /* What has only a few choices goes to the next one each time it is
       pressed, or `step` further, round and round; a trigger is triggered.
       hold: it is where the knob is, or as long as the key is held. */
    int hold, step;
    /* Else it goes from its lowest to its highest; or, with `part`, evenly
       from `low` to `high` (which may be the lower one). */
    int part;
    float low, high;
};
/* 0, or why not. One that is there already, of the same kind and number for
   the same setting, is replaced. */
const char *sacl_board_link(struct sacl_board *, const struct sacl_link *);
/* Those of a pedal (0: of all) and a setting (0: of all of it). How many
   there are; `most` of them told. */
uint32_t sacl_board_links(struct sacl_board *, const char *id, const char *what, struct sacl_link *, uint32_t most);
void sacl_board_unlink(struct sacl_board *, const char *id, const char *what);
/* A MIDI message (midi.h's byte and size). How many links it had. */
int sacl_board_midi(struct sacl_board *, const uint8_t *message, int size);
/* What a link would have for this message: from, channel, number. 0: nothing to link. */
int sacl_link_of(const uint8_t *message, int size, struct sacl_link *);

/* A knob's place, 0 to 1, for a value, and the value for a place: 20 Hz to
   20 kHz are shown with each doubling as wide as the next. */
float sacl_param_part(const struct sacl_param *, float value);
float sacl_param_at(const struct sacl_param *, float part);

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
/* Has a pedal recorded something that nobody saved? */
int sacl_board_unsaved(struct sacl_board *, const char *id);
int sacl_board_get(struct sacl_board *, const char *id, const char *what, float *value);
/* The words of a SACL_TEXT, or the file of a SACL_FILE. 0: none. */
int sacl_board_words(struct sacl_board *, const char *id, const char *what, char *out, size_t size);
const char *sacl_board_name(struct sacl_board *);
void sacl_board_rename(struct sacl_board *, const char *name);
/* ...this. One that crashed or got stuck begins anew with its settings, but
   without what it had recorded. 0, or why it cannot. */
const char *sacl_board_revive(struct sacl_board *, const char *id);

/* 1: mute a pedal that is too slow, for a board that is heard live. */
void sacl_board_watch(struct sacl_board *, int on);

/* In frames, like an effect's. */
uint32_t sacl_board_latency(struct sacl_board *);
uint32_t sacl_board_tail(struct sacl_board *);

#endif
