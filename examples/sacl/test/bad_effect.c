/* SPDX-License-Identifier: GPL-2.0-only
 * bad_effect.c - crashes when it is asked what it is. */
#include "sacl_effect.h"

const struct sacl_effect *sacl_effect_entry(void)
{
    volatile int *volatile nowhere = (volatile int *)16;
    *nowhere = 1;
    return 0;
}
