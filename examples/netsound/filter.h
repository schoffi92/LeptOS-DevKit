#pragma once
/*
 * filter.h - the sound between two samples: for playing at another speed or
 * rate. A windowed sinc of 32 samples, from a table.
 */
#include <stdint.h>

#define FILTER_TAPS   32
#define FILTER_HALF   (FILTER_TAPS / 2)
#define FILTER_PHASES 256

struct filter {
    float tap[FILTER_PHASES + 1][FILTER_TAPS];
};

/* For reading sound of rate `from` at rate `to` (what the lower of the two
   cannot hold is left out). */
void filter_init(struct filter *f, double from, double to);

/* The value at position i + frac (0 <= frac < 1) in a ring of mask + 1
   samples. Uses the samples i - FILTER_HALF + 1 to i + FILTER_HALF. */
float filter_at(const struct filter *f, const float *ring, uint32_t mask, int64_t i, float frac);
