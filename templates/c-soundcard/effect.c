#include <string.h>

#include "effect.h"

void echo_init(struct echo *e, uint32_t delay, float feedback)
{
    memset(e, 0, sizeof *e);
    e->delay = delay < 1 ? 1 : delay > ECHO_MAX ? ECHO_MAX : delay;
    e->feedback = feedback;
}

/*
 * line is a ring of e->delay samples: what came out, the oldest at e->at.
 * For every sample:
 *
 *   1. what comes out is the input plus feedback times the oldest
 *   2. it takes the oldest one's place in line, for the next echo
 *   3. e->at moves on by one; after the last of the ring comes the first
 *
 * e->at stays as it is until the next call: an echo is longer than a block.
 */
void echo_run(struct echo *e, const float *in, float *out, uint32_t frames)
{
    for (uint32_t i = 0; i < frames; i++) {
        float heard = in[i] + e->feedback * e->line[e->at];
        e->line[e->at] = heard;
        out[i] = heard;
        if (++e->at == e->delay)
            e->at = 0;
    }
}
