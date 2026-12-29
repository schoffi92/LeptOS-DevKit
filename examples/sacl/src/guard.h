/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * guard.h - what an effect gives back is looked at before anyone hears it.
 */
#ifndef SACL_GUARD_H
#define SACL_GUARD_H

#include <stdint.h>

enum sacl_fault {
    SACL_FINE,
    SACL_INVALID,       /* not a number, or infinite */
    SACL_TOO_LOUD,      /* over SACL_GUARD_MAX */
    SACL_TOO_SLOW,      /* it takes longer than the sound lasts (board.h) */
    SACL_CRASHED,       /* its process ended (cell.h) */
    SACL_STUCK          /* it gave no answer, and was killed */
};

/* 24 dB over full scale. More than any mix of loops and boosts needs: the
   limiter at the end takes care of what is only loud. */
#define SACL_GUARD_MAX 16.0f

/* Check `count` samples (frames times channels). At the first bad one the
   whole block becomes silence, and so does every one after it, until
   *fault is set to SACL_FINE again. Returns *fault. */
enum sacl_fault sacl_guard(enum sacl_fault *fault, float *samples, uint32_t count);

const char *sacl_fault_name(enum sacl_fault fault);

#endif
