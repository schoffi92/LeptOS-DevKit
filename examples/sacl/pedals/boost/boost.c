/* SPDX-License-Identifier: GPL-2.0-only
 *
 * boost.c - a volume knob, for LeptOS SACL. The smallest useful effect:
 * start here to write one. At 0 dB, or bypassed, not a bit changes.
 */
#include <math.h>
#include <stdlib.h>
#include "sacl_effect.h"

#define GLIDE_MS 10     /* a turned knob gets there over this: no crackle */

enum { P_GAIN, P_BYPASS, P_COUNT };
static const char *const bypass[] = { "On", "Bypassed" };
static const struct sacl_param params[P_COUNT] = {
    { "gain", "Gain", "dB", -20, 20, 0, 0, 0 },
    { "bypass", "Bypass", "", 0, 1, 0, SACL_SWITCH | SACL_WHOLE, bypass },
};

struct boost {
    uint32_t channels, glide;   /* frames */
    float value[P_COUNT];
    float now, goal, step;      /* times the sound */
    uint32_t left;              /* frames until now is goal */
};

static void *create(uint32_t rate, uint32_t channels)
{
    if (!rate || channels < 1 || channels > 2) return 0;
    struct boost *b = calloc(1, sizeof *b);
    if (!b) return 0;
    b->channels = channels;
    b->glide = rate * GLIDE_MS / 1000 + 1;
    b->now = b->goal = 1;
    return b;
}

static void destroy(void *fx) { free(fx); }

static void set(void *fx, uint32_t param, float v)
{
    struct boost *b = fx;
    if (param >= P_COUNT || v != v) return;
    if (v < params[param].min) v = params[param].min;
    if (v > params[param].max) v = params[param].max;
    b->value[param] = param == P_BYPASS ? (float)(v >= 0.5f) : v;
    b->goal = b->value[P_BYPASS] != 0 ? 1 : powf(10, b->value[P_GAIN] / 20);
    b->left = b->glide;
    b->step = (b->goal - b->now) / (float)b->left;
}

static float get(void *fx, uint32_t param)
{
    const struct boost *b = fx;
    return param < P_COUNT ? b->value[param] : 0;
}

static void process(void *fx, float *frame, uint32_t count)
{
    struct boost *b = fx;
    for (; count; count--, frame += b->channels) {
        if (b->left) b->now = --b->left ? b->now + b->step : b->goal;
        for (uint32_t c = 0; c < b->channels; c++) frame[c] *= b->now;
    }
}

const struct sacl_effect *sacl_effect_entry(void)
{
    static const struct sacl_effect boost = {
        SACL_EFFECT_API, "boost", "Clean Boost", params, P_COUNT,
        create, destroy, set, get, process, 0, 0, 0, 0, 0, 0,
    };
    return &boost;
}
