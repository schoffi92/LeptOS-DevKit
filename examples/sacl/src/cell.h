/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * cell.h - an effect in a process of its own. What SACL gets is a struct
 * sacl_effect as if the effect were here, whose functions ask the process
 * (tools/cell.c). If that crashes, or gives no answer for too long and is
 * killed, only this effect is gone: its functions do nothing from then on.
 */
#ifndef SACL_CELL_H
#define SACL_CELL_H

#include "guard.h"
#include "sacl_effect.h"

/* What `library` has, asked in a process that ends again. 0 and *why. */
const struct sacl_effect *sacl_cell_about(const char *program, const char *library, const char *id, const char **why);
void sacl_cell_forget(const struct sacl_effect *);

/* In place of the effect's create(), which has no way to say which it is. */
void *sacl_cell_new(const struct sacl_effect *, uint32_t rate, uint32_t channels);

/* SACL_FINE, SACL_CRASHED or SACL_STUCK. */
enum sacl_fault sacl_cell_fault(const void *fx);

/* ---- Between cell.c and tools/cell.c ------------------------------------- */

#define CELL_FRAMES 256         /* at most, of a sound in one call */

enum cell_op {
    CELL_ABOUT, CELL_START, CELL_SET, CELL_TEXT, CELL_WORDS, CELL_PROCESS, CELL_SEND,
    CELL_LOAD, CELL_LOAD_MORE, CELL_LOAD_MAKE, CELL_LOAD_READY, CELL_INSTALL, CELL_UNLOAD, CELL_SAVE
};

/* What follows it depends on the op. */
struct cell_call { uint32_t op, param, count, from; float value; };

/* Then every parameter's value, a float each; then what the op gives. */
struct cell_answer { uint32_t result, latency, tail, values; };

/* CELL_ABOUT's: then id, name, and for each parameter a cell_param, its id,
   name, unit and choices; each of these words ends with a 0. */
struct cell_about { uint32_t api, params, ins, outs, has; };
struct cell_param { float min, max, def; uint32_t flags, choices; };
enum { CELL_HAS_FILES = 1, CELL_HAS_TEXT = 2, CELL_HAS_SEND = 4, CELL_HAS_PORTS = 8 };

#endif
