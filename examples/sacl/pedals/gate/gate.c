/* SPDX-License-Identifier: GPL-2.0-only
 *
 * gate.c - a noise gate for LeptOS SACL: silence between the notes. It
 * opens when the sound is louder than the threshold, and closes when it has
 * been 4 dB under it for the hold time. Open, it changes not a bit.
 */
#include <math.h>
#include <stdlib.h>
#include "sacl_effect.h"

enum { P_THRESHOLD, P_ATTACK, P_HOLD, P_RELEASE, P_FLOOR, P_BYPASS, P_OPEN, P_COUNT };
static const char *const bypass[] = { "On", "Bypassed" };
static const struct sacl_param params[P_COUNT] = {
    { "threshold", "Threshold", "dB", -80, 0, -50, 0, 0 },
    { "attack", "Attack", "ms", 0.1f, 50, 1, 0, 0 },
    { "hold", "Hold", "ms", 0, 500, 50, 0, 0 },
    { "release", "Release", "ms", 5, 1000, 100, 0, 0 },
    { "floor", "Closed", "dB", -80, 0, -80, 0, 0 },     /* -80: silence */
    { "bypass", "Effect", "", 0, 1, 0, SACL_SWITCH | SACL_WHOLE, bypass },
    { "open", "Open", "", 0, 1, 0, SACL_OUTPUT, 0 },
};

struct gate {
    float rate;
    uint32_t channels, held;
    float want[P_COUNT];
    float opens, closes, floor, up, down, fall;
    float peak, gain;
    int open;
};

static void work_out(struct gate *g)
{
    g->opens = powf(10, g->want[P_THRESHOLD] / 20);
    g->closes = g->opens * 0.631f;
    g->floor = g->want[P_FLOOR] <= -80 ? 0 : powf(10, g->want[P_FLOOR] / 20);
    g->up = 1000 / (g->want[P_ATTACK] * g->rate);
    /* Release: the time for 60 dB. */
    g->down = expf(-6.9078f * 1000 / (g->want[P_RELEASE] * g->rate));
    g->fall = expf(-1 / (0.010f * g->rate));
}

static void *create(uint32_t rate, uint32_t channels)
{
    if (rate < 4000 || rate > 192000 || channels < 1 || channels > 2) return 0;
    struct gate *g = calloc(1, sizeof *g);
    if (!g) return 0;
    g->rate = (float)rate;
    g->channels = channels;
    for (int i = 0; i < P_COUNT; i++) g->want[i] = params[i].def;
    work_out(g);
    return g;
}

static void destroy(void *fx) { free(fx); }

static void set(void *fx, uint32_t param, float v)
{
    struct gate *g = fx;
    if (param >= P_OPEN || v != v) return;
    if (v < params[param].min) v = params[param].min;
    if (v > params[param].max) v = params[param].max;
    g->want[param] = param == P_BYPASS ? (float)(v >= 0.5f) : v;
    work_out(g);
}

static float get(void *fx, uint32_t param)
{
    struct gate *g = fx;
    return param == P_OPEN ? (float)(g->open || g->want[P_BYPASS] != 0) : param < P_COUNT ? g->want[param] : 0;
}

static void process(void *fx, float *x, uint32_t count)
{
    struct gate *g = fx;
    const uint32_t ch = g->channels, hold = (uint32_t)(g->want[P_HOLD] * g->rate / 1000);
    const int off = g->want[P_BYPASS] != 0;
    for (; count--; x += ch) {
        float now = fabsf(x[0]);
        if (ch == 2) now = fmaxf(now, fabsf(x[1]));
        if (!(now < 1e6f)) now = 0;
        g->peak = now > g->peak * g->fall ? now : g->peak * g->fall;
        if (g->peak < 1e-9f) g->peak = 0;
        if (g->peak > g->opens) { g->open = 1; g->held = hold; }
        else if (g->open && g->peak >= g->closes) g->held = hold;
        else if (g->open && !g->held--) { g->open = 0; g->held = 0; }
        if (g->open || off) {
            if (g->gain == 1) continue;
            g->gain = g->gain + g->up < 1 ? g->gain + g->up : 1;
        } else {
            g->gain = g->floor + (g->gain - g->floor) * g->down;
            if (fabsf(g->gain - g->floor) < 1e-5f) g->gain = g->floor;
        }
        for (uint32_t c = 0; c < ch; c++) x[c] *= g->gain;
    }
}

const struct sacl_effect *sacl_effect_entry(void)
{
    static const struct sacl_effect gate = {
        SACL_EFFECT_API, "gate", "Noise Gate", params, P_COUNT,
        create, destroy, set, get, process, 0, 0, 0, 0, 0, 0,
    };
    return &gate;
}
