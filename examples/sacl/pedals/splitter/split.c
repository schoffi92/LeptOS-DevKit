/* SPDX-License-Identifier: GPL-2.0-only
 *
 * split.c - one input to two outputs, each with its volume, for LeptOS
 * SACL: to send a sound two ways. With both at 1, both are the input, bit
 * for bit.
 */
#include <stdlib.h>
#include "sacl_effect.h"

#define GLIDE_MS 10     /* from silence to volume 1: no clicks */

enum { P_TO, P_VOLUME_A, P_VOLUME_B, P_COUNT };
static const char *const to[] = { "Both", "Only A", "Only B" };
static const struct sacl_param params[P_COUNT] = {
    { "to", "Send to", "", 0, 2, 0, SACL_SWITCH | SACL_WHOLE, to },
    { "volume1", "Volume A", "", 0, 2, 1, 0, 0 },
    { "volume2", "Volume B", "", 0, 2, 1, 0, 0 },
};

struct split {
    uint32_t channels;
    float step, now[2], value[P_COUNT];
};

static void *create(uint32_t rate, uint32_t channels)
{
    if (rate < 1000 || channels < 1 || channels > 2) return 0;
    struct split *s = calloc(1, sizeof *s);
    if (!s) return 0;
    s->channels = channels;
    s->step = 1000.0f / (GLIDE_MS * (float)rate);
    for (int i = 0; i < P_COUNT; i++) s->value[i] = params[i].def;
    s->now[0] = s->now[1] = 1;
    return s;
}

static void destroy(void *fx) { free(fx); }

static void set(void *fx, uint32_t param, float v)
{
    if (param >= P_COUNT || v != v) return;
    if (v < params[param].min) v = params[param].min;
    if (v > params[param].max) v = params[param].max;
    if (param == P_TO) v = (float)(int)(v + 0.5f);
    ((struct split *)fx)->value[param] = v;
}

static float get(void *fx, uint32_t param)
{
    return param < P_COUNT ? ((struct split *)fx)->value[param] : 0;
}

static float toward(float now, float goal, float step)
{
    if (now < goal) return now + step < goal ? now + step : goal;
    return now - step > goal ? now - step : goal;
}

static void process(void *fx, float *const *sound, uint32_t count)
{
    struct split *s = fx;
    const float a = s->value[P_TO] == 2 ? 0 : s->value[P_VOLUME_A];
    const float b = s->value[P_TO] == 1 ? 0 : s->value[P_VOLUME_B];
    float *one = sound[0], *two = sound[1];
    for (; count; count--) {
        s->now[0] = toward(s->now[0], a, s->step);
        s->now[1] = toward(s->now[1], b, s->step);
        for (uint32_t c = 0; c < s->channels; c++, one++, two++) {
            float v = *one;
            *one = v * s->now[0];
            *two = v * s->now[1];
        }
    }
}

const struct sacl_effect *sacl_effect_entry(void)
{
    static const struct sacl_ports ports = { 1, 2, process };
    static const struct sacl_effect split = {
        SACL_EFFECT_API, "split", "Splitter", params, P_COUNT,
        create, destroy, set, get, 0, 0, 0, 0, 0, 0, &ports,
    };
    return &split;
}
