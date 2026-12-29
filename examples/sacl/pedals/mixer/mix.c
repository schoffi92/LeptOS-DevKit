/* SPDX-License-Identifier: GPL-2.0-only
 *
 * mix.c - two inputs to one output, each with its volume, for LeptOS SACL.
 * Two sounds together can be too loud for the output, which cuts the tops
 * off: the light says so. (Turning both to 0.5 is always enough.)
 */
#include <math.h>
#include <stdlib.h>
#include "sacl_effect.h"

#define GLIDE_MS 10     /* from silence to volume 1: no clicks */

enum { P_VOLUME_1, P_VOLUME_2, P_LEVEL_1, P_LEVEL_2, P_LOUD, P_COUNT };
static const char *const no_yes[] = { "No", "Yes" };
static const struct sacl_param params[P_COUNT] = {
    { "volume1", "Volume 1", "", 0, 2, 1, 0, 0 },
    { "volume2", "Volume 2", "", 0, 2, 1, 0, 0 },
    { "level1", "Level 1", "", 0, 1, 0, SACL_OUTPUT, 0 },
    { "level2", "Level 2", "", 0, 1, 0, SACL_OUTPUT, 0 },
    { "loud", "Too loud", "", 0, 1, 0, SACL_OUTPUT | SACL_SWITCH, no_yes },
};

struct mix {
    uint32_t channels, rate, loud;      /* loud: frames the light stays on */
    float step, fall, now[2], volume[2], level[2];
};

static void *create(uint32_t rate, uint32_t channels)
{
    if (rate < 1000 || channels < 1 || channels > 2) return 0;
    struct mix *m = calloc(1, sizeof *m);
    if (!m) return 0;
    m->channels = channels;
    m->rate = rate;
    m->step = 1000.0f / (GLIDE_MS * (float)rate);
    m->fall = 2.0f / (float)rate;       /* the bars: down in half a second */
    m->now[0] = m->now[1] = m->volume[0] = m->volume[1] = 1;
    return m;
}

static void destroy(void *fx) { free(fx); }

static void set(void *fx, uint32_t param, float v)
{
    if (param > P_VOLUME_2 || v != v) return;
    ((struct mix *)fx)->volume[param] = v < 0 ? 0 : v > 2 ? 2 : v;
}

static float get(void *fx, uint32_t param)
{
    const struct mix *m = fx;
    switch (param) {
    case P_VOLUME_1: case P_VOLUME_2: return m->volume[param];
    case P_LEVEL_1: case P_LEVEL_2: return m->level[param - P_LEVEL_1] < 1 ? m->level[param - P_LEVEL_1] : 1;
    case P_LOUD: return (float)(m->loud > 0);
    }
    return 0;
}

static float toward(float now, float goal, float step)
{
    if (now < goal) return now + step < goal ? now + step : goal;
    return now - step > goal ? now - step : goal;
}

static void process(void *fx, float *const *sound, uint32_t count)
{
    struct mix *m = fx;
    float *one = sound[0];
    const float *two = sound[1];
    for (; count; count--) {
        float top[2] = { 0, 0 };
        for (int i = 0; i < 2; i++) m->now[i] = toward(m->now[i], m->volume[i], m->step);
        if (m->loud) m->loud--;
        for (uint32_t c = 0; c < m->channels; c++, one++, two++) {
            float a = *one * m->now[0], b = *two * m->now[1];
            *one = a + b;
            top[0] = fmaxf(top[0], fabsf(a));
            top[1] = fmaxf(top[1], fabsf(b));
            if (fabsf(a + b) > 1.0001f) m->loud = m->rate;
        }
        for (int i = 0; i < 2; i++) {
            m->level[i] = m->level[i] > m->fall ? m->level[i] - m->fall : 0;
            if (top[i] > m->level[i]) m->level[i] = top[i] < 1 ? top[i] : 1;
        }
    }
}

const struct sacl_effect *sacl_effect_entry(void)
{
    static const struct sacl_ports ports = { 2, 1, process };
    static const struct sacl_effect mix = {
        SACL_EFFECT_API, "mix", "Mixer", params, P_COUNT,
        create, destroy, set, get, 0, 0, 0, 0, 0, 0, &ports,
    };
    return &mix;
}
