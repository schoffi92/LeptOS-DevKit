/* SPDX-License-Identifier: GPL-2.0-only
 *
 * comp.c - a compressor for LeptOS SACL: what is louder than the threshold
 * gets quieter, so that loud and quiet come closer together. Both channels
 * get the same, so nothing moves from left to right. While there is nothing
 * to turn down, and no make-up, it changes not a bit.
 */
#include <math.h>
#include <stdlib.h>
#include "sacl_effect.h"

#define KNEE  6.0f              /* dB: it begins gently, 3 dB under the threshold */
#define GLIDE 0.005f            /* seconds for a turned knob */

enum { P_THRESHOLD, P_RATIO, P_ATTACK, P_RELEASE, P_MAKEUP, P_MIX, P_BYPASS, P_REDUCTION, P_COUNT };
static const char *const bypass[] = { "On", "Bypassed" };
static const struct sacl_param params[P_COUNT] = {
    { "threshold", "Threshold", "dB", -60, 0, -20, 0, 0 },
    { "ratio", "Ratio", ": 1", 1, 20, 4, 0, 0 },
    { "attack", "Attack", "ms", 0.1f, 100, 10, 0, 0 },
    { "release", "Release", "ms", 10, 1000, 150, 0, 0 },
    { "makeup", "Make-up", "dB", 0, 24, 0, 0, 0 },
    { "mix", "Mix", "", 0, 1, 1, 0, 0 },
    { "bypass", "Effect", "", 0, 1, 0, SACL_SWITCH | SACL_WHOLE, bypass },
    { "reduction", "Turned down", "dB", 0, 30, 0, SACL_OUTPUT, 0 },
};

struct comp {
    float rate;
    uint32_t channels;
    float want[P_COUNT];
    float slope, attack, release, glide;
    float makeup, wet;          /* where they are by now */
    float peak, down;           /* dB */
};

static void work_out(struct comp *c)
{
    c->slope = 1 - 1 / c->want[P_RATIO];
    c->attack = 1 - expf(-1000 / (c->want[P_ATTACK] * c->rate));
    c->release = 1 - expf(-1000 / (c->want[P_RELEASE] * c->rate));
}

static void *create(uint32_t rate, uint32_t channels)
{
    if (rate < 4000 || rate > 192000 || channels < 1 || channels > 2) return 0;
    struct comp *c = calloc(1, sizeof *c);
    if (!c) return 0;
    c->rate = (float)rate;
    c->channels = channels;
    c->glide = 1 / (GLIDE * c->rate);
    c->makeup = c->wet = 1;
    for (int i = 0; i < P_COUNT; i++) c->want[i] = params[i].def;
    work_out(c);
    return c;
}

static void destroy(void *fx) { free(fx); }

static void set(void *fx, uint32_t param, float v)
{
    struct comp *c = fx;
    if (param >= P_REDUCTION || v != v) return;
    if (v < params[param].min) v = params[param].min;
    if (v > params[param].max) v = params[param].max;
    c->want[param] = param == P_BYPASS ? (float)(v >= 0.5f) : v;
    work_out(c);
}

static float get(void *fx, uint32_t param)
{
    struct comp *c = fx;
    if (param == P_REDUCTION) return c->want[P_BYPASS] != 0 ? 0 : c->down < 30 ? c->down : 30;
    return param < P_COUNT ? c->want[param] : 0;
}

static float toward(float at, float goal, float step)
{
    return at < goal ? (at + step < goal ? at + step : goal) : (at - step > goal ? at - step : goal);
}

static void process(void *fx, float *x, uint32_t count)
{
    struct comp *c = fx;
    const uint32_t ch = c->channels;
    const float makeup = powf(10, c->want[P_MAKEUP] / 20), wet = c->want[P_BYPASS] != 0 ? 0 : c->want[P_MIX];
    const float threshold = c->want[P_THRESHOLD], quiet = powf(10, (threshold - KNEE / 2) / 20);
    for (; count--; x += ch) {
        float now = fabsf(x[0]), over = 0;
        if (ch == 2) now = fmaxf(now, fabsf(x[1]));
        if (now > quiet && now < 1e6f) {
            float d = 20 * log10f(now) - threshold;
            over = c->slope * (d >= KNEE / 2 ? d : (d + KNEE / 2) * (d + KNEE / 2) / (2 * KNEE));
        }
        /* First the slow fall, then the rise: so the attack does not
           depend on the release, and a low note does not ripple. */
        c->peak = over > c->peak ? over : c->peak + (over - c->peak) * c->release;
        c->down += (c->peak - c->down) * c->attack;
        if (c->peak < 1e-4f && c->down < 1e-4f) c->peak = c->down = 0;
        if (c->makeup != makeup) c->makeup = toward(c->makeup, makeup, c->glide * (makeup + 1));
        if (c->wet != wet) c->wet = toward(c->wet, wet, c->glide);
        float gain = c->down == 0 ? c->makeup : c->makeup * expf(c->down * -0.11512925f);
        gain = c->wet == 1 ? gain : 1 + (gain - 1) * c->wet;
        if (gain != 1) for (uint32_t k = 0; k < ch; k++) x[k] *= gain;
    }
}

const struct sacl_effect *sacl_effect_entry(void)
{
    static const struct sacl_effect comp = {
        SACL_EFFECT_API, "comp", "Compressor", params, P_COUNT,
        create, destroy, set, get, process, 0, 0, 0, 0, 0, 0,
    };
    return &comp;
}
