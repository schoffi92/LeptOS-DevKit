/* SPDX-License-Identifier: LGPL-2.1-only
 * guard.c - see guard.h. */
#include <string.h>
#include "guard.h"

enum sacl_fault sacl_guard(enum sacl_fault *fault, float *samples, uint32_t count)
{
    for (uint32_t i = 0; i < count && *fault == SACL_FINE; i++) {
        /* By its bits: compilers may assume away tests for NaN. */
        uint32_t bits;
        memcpy(&bits, &samples[i], sizeof bits);
        if ((bits & 0x7f800000) == 0x7f800000) *fault = SACL_INVALID;
        else if (samples[i] > SACL_GUARD_MAX || samples[i] < -SACL_GUARD_MAX) *fault = SACL_TOO_LOUD;
    }
    if (*fault != SACL_FINE) memset(samples, 0, count * sizeof *samples);
    return *fault;
}

const char *sacl_fault_name(enum sacl_fault fault)
{
    return fault == SACL_INVALID ? "invalid numbers" : fault == SACL_TOO_LOUD ? "far too loud" : fault == SACL_TOO_SLOW ? "too slow" : fault == SACL_CRASHED ? "it crashed" : fault == SACL_STUCK ? "it was stuck" : "fine";
}
