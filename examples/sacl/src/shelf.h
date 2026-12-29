/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * shelf.h - the pedals there are: the .saclpedal files of a folder, each
 * loaded when it is first used, with its effects' libraries.
 */
#ifndef SACL_SHELF_H
#define SACL_SHELF_H

#include <stdint.h>
#include "json.h"
#include "sacl_effect.h"

#define SACL_CHAIN 8            /* effects in a pedal */
#define SACL_ID    32           /* bytes of an id, with its zero */

struct sacl_pedal {
    char id[SACL_ID], version[16];
    struct json *doc;           /* pedal.json */
    unsigned char *face;        /* its picture, a PNG file, or 0 */
    size_t face_size;
    uint32_t effects, ins, outs;
    struct { char id[SACL_ID]; const struct sacl_effect *fx; int cell; } chain[SACL_CHAIN];
    struct sacl_pedal *next;
};

struct sacl_shelf;

/* `folder`: or several, with a colon between them; what is in two is taken
   from the first.
   `cache`: a folder of the user's own, for the effects' libraries (0: the
   libraries are found by name, ID.so, as the program was linked with them).
   0: not enough memory. */
struct sacl_shelf *sacl_shelf_new(const char *folder, const char *cache);
/* Effects run in processes of their own from now on (cell.h). program: where
   tools/cell.c's is. */
void sacl_shelf_cells(struct sacl_shelf *, const char *program);
/* Not before every board that uses it is gone. */
void sacl_shelf_free(struct sacl_shelf *);

/* 0 and *why if there is none, or it is no good. */
const struct sacl_pedal *sacl_shelf_find(struct sacl_shelf *, const char *id, const char **why);

/* All there are, each once, without loading them. doc: its pedal.json. */
void sacl_shelf_each(struct sacl_shelf *, void (*tell)(void *user, const char *id, const struct json *doc), void *user);

/* The pedal.json of a pack, wherever it is; json_free() it. 0 and *why. */
struct json *sacl_pack_about(const char *path, const char **why);

/* What a library has; 0 if it does not load, or something is missing. It
   stays loaded. */
const struct sacl_effect *sacl_effect_open(const char *library, const char *id);

/* Letters, digits, - and _ only: it may become part of a file's name. */
int sacl_id_good(const char *id);

#endif
