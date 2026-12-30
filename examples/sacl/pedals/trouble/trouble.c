/* SPDX-License-Identifier: GPL-2.0-only
 *
 * trouble.c - an effect that goes wrong on purpose: a TEST TOOL for LeptOS
 * SACL, which must mute it and keep all other sound playing.
 *
 * It lets sound through until one of its buttons is pressed. "Behave" makes
 * it well again, but from "stuck" and "crash", which end it.
 */
#include <math.h>
#include <stdlib.h>
#include <time.h>
#include "sacl_effect.h"

enum { P_LOUD, P_INVALID, P_SLOW, P_STUCK, P_CRASH, P_BEHAVE, P_BROKEN, P_COUNT };
static const char *const no_yes[] = { "No", "Yes" };
#define BUTTON(id, name) { id, name, "", 0, 1, 0, SACL_TRIGGER, 0 }
static const struct sacl_param params[P_COUNT] = {
    BUTTON("loud", "Too loud"),         /* 60 dB louder, and never silent */
    BUTTON("invalid", "Not a number"),
    BUTTON("slow", "Too slow"),         /* three times as long as it has */
    BUTTON("stuck", "Stuck"),           /* process() never returns */
    BUTTON("crash", "Crash"),
    BUTTON("behave", "Behave"),
    { "broken", "Broken", "", 0, 1, 0, SACL_OUTPUT | SACL_SWITCH, no_yes },
};

struct trouble { uint32_t rate, channels, fault; };     /* P_BEHAVE: none */

static void *create(uint32_t rate, uint32_t channels)
{
    if (!rate || channels < 1 || channels > 2) return 0;
    struct trouble *t = calloc(1, sizeof *t);
    if (!t) return 0;
    t->rate = rate;
    t->channels = channels;
    t->fault = P_BEHAVE;
    return t;
}

static void destroy(void *fx) { free(fx); }

static void set(void *fx, uint32_t param, float v)
{
    if (param <= P_BEHAVE && v >= 0.5f) ((struct trouble *)fx)->fault = param;
}

static float get(void *fx, uint32_t param)
{
    return (float)(param == P_BROKEN && ((struct trouble *)fx)->fault != P_BEHAVE);
}

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static void process(void *fx, float *frames, uint32_t count)
{
    struct trouble *t = fx;
    uint32_t samples = count * t->channels;
    switch (t->fault) {
    case P_LOUD:
        for (uint32_t i = 0; i < samples; i++) frames[i] = frames[i] * 1000 + (i & t->channels ? 100 : -100);
        break;
    case P_INVALID:
        for (uint32_t i = 0; i < samples; i++) frames[i] = i % 2 ? NAN : INFINITY;
        break;
    case P_SLOW:
        for (double end = now() + 3.0 * count / t->rate; now() < end;) { }
        break;
    case P_STUCK:
        for (volatile int on = 1; on;) { }
        break;
    case P_CRASH:
        { volatile int *volatile nowhere = (volatile int *)16; *nowhere = 1; }
        break;
    }
}

const struct sacl_effect *sacl_effect_entry(void)
{
    static const struct sacl_effect trouble = {
        SACL_EFFECT_API, "trouble", "Troublemaker", params, P_COUNT,
        create, destroy, set, get, process, 0, 0, 0, 0, 0, 0,
    };
    return &trouble;
}
