/* SPDX-License-Identifier: GPL-2.0-only
 *
 * delay.c - an echo for LeptOS SACL. The sound itself goes through as it
 * is; the echoes are added. Another time does not bend their pitch: the old
 * one fades into the new.
 */
#include <math.h>
#include <stdlib.h>
#include "sacl_effect.h"

#define MOST  2                 /* seconds */
#define FADE  0.03f             /* from one time to the next */
#define GLIDE 0.005f

enum { P_TIME, P_REPEAT, P_ECHO, P_TONE, P_WAY, P_BYPASS, P_COUNT };
static const char *const ways[] = { "Straight", "Side to side" };
static const char *const bypass[] = { "On", "Bypassed" };
static const struct sacl_param params[P_COUNT] = {
    { "time", "Time", "ms", 10, MOST * 1000, 350, 0, 0 },
    { "repeat", "Repeat", "", 0, 0.95f, 0.35f, 0, 0 },
    { "echo", "Echo", "", 0, 1, 0.35f, 0, 0 },
    { "tone", "Tone", "Hz", 500, 16000, 6000, 0, 0 },
    { "way", "Way", "", 0, 1, 0, SACL_SWITCH | SACL_WHOLE, ways },
    { "bypass", "Effect", "", 0, 1, 0, SACL_SWITCH | SACL_WHOLE, bypass },
};

struct delay {
    float rate;
    uint32_t channels, size, at;
    uint32_t filled;            /* frames of the line that are ours: the rest is silence */
    uint32_t time, next;        /* frames; next: fading there */
    float fade, want[P_COUNT];
    float echo, dull, low[2];
    uint32_t quiet;             /* frames since something came in */
    float line[];
};

static void *create(uint32_t rate, uint32_t channels)
{
    if (rate < 4000 || rate > 192000 || channels < 1 || channels > 2) return 0;
    uint32_t size = rate * MOST + 1;
    struct delay *d = calloc(1, sizeof *d + (size_t)size * channels * sizeof(float));
    if (!d) return 0;
    d->rate = (float)rate;
    d->channels = channels;
    d->size = d->quiet = size;
    for (int i = 0; i < P_COUNT; i++) d->want[i] = params[i].def;
    d->echo = d->want[P_ECHO];
    d->time = d->next = (uint32_t)(d->want[P_TIME] * d->rate / 1000 + 0.5f);
    d->dull = 1 - expf(-6.2831853f * fminf(d->want[P_TONE] / d->rate, 0.45f));
    d->quiet = 0xffffffff;
    return d;
}

static void destroy(void *fx) { free(fx); }

static void set(void *fx, uint32_t param, float v)
{
    struct delay *d = fx;
    if (param >= P_COUNT || v != v) return;
    if (v < params[param].min) v = params[param].min;
    if (v > params[param].max) v = params[param].max;
    d->want[param] = params[param].flags & SACL_WHOLE ? (float)(v >= 0.5f) : v;
    d->dull = 1 - expf(-6.2831853f * fminf(d->want[P_TONE] / d->rate, 0.45f));
}

static float get(void *fx, uint32_t param)
{
    return param < P_COUNT ? ((struct delay *)fx)->want[param] : 0;
}

static float back(const struct delay *d, uint32_t by, uint32_t c)
{
    if (by > d->filled) return 0;
    return d->line[(d->at >= by ? d->at - by : d->at + d->size - by) * d->channels + c];
}

static void process(void *fx, float *x, uint32_t count)
{
    struct delay *d = fx;
    const uint32_t ch = d->channels;
    const int off = d->want[P_BYPASS] != 0, cross = ch == 2 && d->want[P_WAY] != 0;
    const float echo = off ? 0 : d->want[P_ECHO], repeat = d->want[P_REPEAT];
    const float glide = 1 / (GLIDE * d->rate), fade = 1 / (FADE * d->rate);
    const uint32_t time = (uint32_t)(d->want[P_TIME] * d->rate / 1000 + 0.5f);
    for (; count--; x += ch) {
        if (d->echo != echo) d->echo = d->echo < echo ? fminf(d->echo + glide, echo) : fmaxf(d->echo - glide, echo);
        if (off && d->echo == 0) { d->filled = 0; d->low[0] = d->low[1] = 0; d->quiet = 0xffffffff; continue; }
        if (d->next == d->time && time != d->time) { d->next = time; d->fade = 0; }
        float e[2] = { 0, 0 }, in[2] = { 0, 0 };
        int any = 0;
        for (uint32_t c = 0; c < ch; c++) {
            e[c] = back(d, d->time, c);
            if (d->next != d->time) e[c] += (back(d, d->next, c) - e[c]) * d->fade;
            d->low[c] += (e[c] - d->low[c]) * d->dull;
            if (fabsf(d->low[c]) < 1e-9f) d->low[c] = 0;
            e[c] = d->low[c];
            in[c] = fabsf(x[c]) < 1e6f ? x[c] : 0;      /* a bad number would go round for ever */
            any |= in[c] != 0;
        }
        if (d->next != d->time && (d->fade += fade) >= 1) d->time = d->next;
        if (any) d->quiet = 0; else if (d->quiet < 0xffffffff) d->quiet++;
        float *to = &d->line[d->at * ch];
        if (cross) {            /* from the left to the right and back */
            to[0] = (in[0] + in[1]) / 2 + e[1] * repeat;
            to[1] = e[0];
        } else for (uint32_t c = 0; c < ch; c++) to[c] = in[c] + e[c] * repeat;
        if (++d->at == d->size) d->at = 0;
        if (d->filled < d->size - 1) d->filled++;
        if (d->echo != 0) for (uint32_t c = 0; c < ch; c++) if (e[c] != 0) x[c] += e[c] * d->echo;
    }
}

/* Until the echoes are 80 dB down. */
static uint32_t tail(void *fx)
{
    struct delay *d = fx;
    if (d->want[P_BYPASS] != 0 || d->want[P_ECHO] == 0 || d->quiet == 0xffffffff) return 0;
    float r = d->want[P_REPEAT], times = r <= 1e-4f ? 1 : 1 + ceilf(-9.21f / logf(r));
    if (d->want[P_WAY] != 0) times *= 2;
    float all = times * (float)(d->time > d->next ? d->time : d->next) + 0.05f * d->rate;
    return (float)d->quiet >= all ? 0 : (uint32_t)(all - (float)d->quiet);
}

const struct sacl_effect *sacl_effect_entry(void)
{
    static const struct sacl_effect delay = {
        SACL_EFFECT_API, "delay", "Delay", params, P_COUNT,
        create, destroy, set, get, process, 0, tail, 0, 0, 0, 0,
    };
    return &delay;
}
