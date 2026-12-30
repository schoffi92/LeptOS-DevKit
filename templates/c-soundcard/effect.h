#pragma once
#include <stdint.h>

/*
 * An echo for one channel. What came out `delay` frames ago comes again,
 * quieter, and so does the echo of that, until nothing is left of it.
 */
#define ECHO_MAX 48000                  /* the longest delay, in frames */

struct echo {
    float    line[ECHO_MAX];            /* what came out: the last `delay` frames */
    uint32_t delay;                     /* 1 to ECHO_MAX */
    uint32_t at;                        /* where in line the oldest frame is */
    float    feedback;                  /* how loud it comes again: 0 to below 1 */
};

void echo_init(struct echo *e, uint32_t delay, float feedback);

/* `frames` samples from in to out. */
void echo_run(struct echo *e, const float *in, float *out, uint32_t frames);
