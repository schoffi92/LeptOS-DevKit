/* SPDX-License-Identifier: LGPL-2.1-only
 * protect.c - see protect.h. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "protect.h"

#define ONE     (1u << 24)              /* a gain of 1: whole numbers, so that their sum stays exact */
#define AHEAD   0.0015f                 /* seconds the peaks are seen before they come */
#define GLIDE   0.02f                   /* seconds from one setting to another */
#define RELEASE 0.15f                   /* seconds: up again after a peak */
#define MEMORY  1.0f                    /* seconds the average looks back */
#define SQRT1_2_ 0.70710678118654752

struct sacl_protect {
    float rate;
    uint32_t channels, n;               /* n: frames seen ahead, and this one */
    struct sacl_output want;
    float volume, ceiling, cut, on;     /* where they are now: gains, and parts from 0 to 1 */
    float to_volume, to_ceiling, to_cut, to_on;
    double b, a1, a2, z[2][2];          /* the low cut: b * (1, -2, 1) */
    double square, limit;               /* the average of the squares, and its most */
    float *sound;                       /* the last n frames, a ring, as `gains` */
    uint32_t *gains, at;
    uint64_t sum;
    uint32_t gain, up;
    struct { uint32_t when, gain; } *least;     /* falling candidates, a ring */
    uint32_t first, held, now;
    float most_held;
};

static float within(float v, float least, float most, float first) { return v != v ? first : v < least ? least : v > most ? most : v; }

void sacl_output_mend(struct sacl_output *o)
{
    static const struct sacl_output first = SACL_OUTPUT_FIRST;
    o->volume = within(o->volume, -60, 0, first.volume);
    o->protect = o->protect != 0;
    o->highest = within(o->highest, -24, 0, first.highest);
    o->average = within(o->average, -30, 0, first.average);
    o->low_cut = o->low_cut <= 0 ? 0 : within(o->low_cut, 10, 300, first.low_cut);
}

static float gain_of(float db) { return db <= -60 ? 0 : powf(10, db / 20); }

void sacl_protect_set(struct sacl_protect *p, const struct sacl_output *o)
{
    const float before = p->want.low_cut;
    p->want = *o;
    sacl_output_mend(&p->want);
    p->to_volume = gain_of(p->want.volume);
    p->to_ceiling = gain_of(p->want.highest);
    p->to_on = (float)p->want.protect;
    p->to_cut = p->want.protect && p->want.low_cut > 0;
    p->limit = p->want.average < 0 ? pow(10, p->want.average / 10) : 1e30;
    if (p->want.low_cut > 0 && p->want.low_cut != before) {
        const double w = 2 * 3.14159265358979323846 * p->want.low_cut / p->rate, c = cos(w), alpha = sin(w) * SQRT1_2_, a0 = 1 + alpha;
        p->b = (1 + c) / 2 / a0;
        p->a1 = -2 * c / a0;
        p->a2 = (1 - alpha) / a0;
    }
}

struct sacl_protect *sacl_protect_new(uint32_t rate, uint32_t channels)
{
    static const struct sacl_output first = SACL_OUTPUT_FIRST;
    if (rate < 4000 || rate > 192000 || channels < 1 || channels > 2) return 0;
    struct sacl_protect *p = calloc(1, sizeof *p);
    if (!p) return 0;
    p->rate = (float)rate;
    p->channels = channels;
    p->n = (uint32_t)(AHEAD * p->rate) + 1;
    p->sound = calloc((size_t)p->n * channels, sizeof *p->sound);
    p->gains = calloc(p->n, sizeof *p->gains);
    p->least = calloc(p->n, sizeof *p->least);
    if (!p->sound || !p->gains || !p->least) { sacl_protect_free(p); return 0; }
    for (uint32_t i = 0; i < p->n; i++) p->gains[i] = ONE;
    p->sum = (uint64_t)p->n * ONE;
    p->gain = ONE;
    p->up = (uint32_t)((float)ONE / (RELEASE * p->rate)) + 1;
    sacl_protect_set(p, &first);
    p->volume = p->to_volume;
    p->ceiling = p->to_ceiling;
    p->on = p->to_on;
    p->cut = p->to_cut;
    return p;
}

void sacl_protect_free(struct sacl_protect *p)
{
    if (!p) return;
    free(p->sound);
    free(p->gains);
    free(p->least);
    free(p);
}

uint32_t sacl_protect_latency(const struct sacl_protect *p) { return p->n - 1; }

float sacl_protect_held(struct sacl_protect *p)
{
    const float most = p->most_held;
    p->most_held = 0;
    return most;
}

static float nearer(float v, float to, float step) { return v < to ? fminf(v + step, to) : fmaxf(v - step, to); }

/* By its bits: compilers may assume away tests for NaN. */
static float sound_only(float v)
{
    uint32_t bits;
    memcpy(&bits, &v, sizeof bits);
    return (bits & 0x7f800000) == 0x7f800000 ? 0 : v > 1000 ? 1000 : v < -1000 ? -1000 : v;
}

void sacl_protect_process(struct sacl_protect *p, float *x, uint32_t count)
{
    const uint32_t ch = p->channels, n = p->n;
    const float step = 1 / (GLIDE * p->rate);
    const double follow = 1 / (MEMORY * (double)p->rate);
    double lowest = 1;                  /* of the gains */
    for (; count--; x += ch, p->now++) {
        float top = 0;
        double loud = 0;
        p->volume = nearer(p->volume, p->to_volume, step);
        p->ceiling = nearer(p->ceiling, p->to_ceiling, step);
        p->cut = nearer(p->cut, p->to_cut, step);
        p->on = nearer(p->on, p->to_on, step);
        for (uint32_t c = 0; c < ch; c++) {
            float v = sound_only(x[c]) * p->volume;
            /* The filter always hears, so that it can come in at any time. */
            double *z = p->z[c], y = p->b * v + z[0];
            z[0] = -2 * p->b * v - p->a1 * y + z[1];
            z[1] = p->b * v - p->a2 * y;
            if (fabs(z[0]) < 1e-20 && fabs(z[1]) < 1e-20) z[0] = z[1] = 0;
            if (p->cut > 0) v += p->cut * ((float)y - v);
            x[c] = v;
        }
        /* Peaks. */
        for (uint32_t c = 0; c < ch; c++) top = fmaxf(top, fabsf(x[c]));
        uint32_t need = ONE;
        if (p->on > 0 && top > p->ceiling) need = (uint32_t)((1 + p->on * (p->ceiling / top - 1)) * (float)ONE);
        if (p->held && p->now - p->least[p->first].when >= n) { p->first = (p->first + 1) % n; p->held--; }
        while (p->held && p->least[(p->first + p->held - 1) % n].gain >= need) p->held--;
        const uint32_t free_one = (p->first + p->held++) % n;
        p->least[free_one].when = p->now;
        p->least[free_one].gain = need;
        const uint32_t least = p->least[p->first].gain, up = p->gain < ONE - p->up ? p->gain + p->up : ONE;
        p->gain = up < least ? up : least;
        p->sum += p->gain;
        p->sum -= p->gains[p->at];
        p->gains[p->at] = p->gain;
        /* In with this frame, out with the one n - 1 before it. */
        memcpy(&p->sound[p->at * ch], x, ch * sizeof *x);
        if (++p->at == n) p->at = 0;
        memcpy(x, &p->sound[p->at * ch], ch * sizeof *x);
        double g = 1;
        if (p->sum != (uint64_t)n * ONE) {
            g = (double)p->sum / n / ONE;
            for (uint32_t c = 0; c < ch; c++) x[c] *= (float)g;
        }
        /* Rounding, or a ceiling that has just come down. */
        if (p->on == 1) for (uint32_t c = 0; c < ch; c++) x[c] = x[c] > p->ceiling ? p->ceiling : x[c] < -p->ceiling ? -p->ceiling : x[c];
        /* What stays loud. After the peaks: what counts is what gets out, and
           one burst, however loud, is soon forgotten. */
        for (uint32_t c = 0; c < ch; c++) loud = fmax(loud, (double)x[c] * x[c]);
        p->square += (loud - p->square) * follow;
        if (p->square < 1e-20) p->square = 0;
        double quieter = 1;
        if (p->on > 0 && p->square > p->limit) {
            quieter = 1 + p->on * (sqrt(p->limit / p->square) - 1);
            for (uint32_t c = 0; c < ch; c++) x[c] *= (float)quieter;
        }
        lowest = fmin(lowest, g * quieter);
    }
    if (lowest < 1) p->most_held = fmaxf(p->most_held, (float)(-20 * log10(fmax(lowest, 1e-6))));
}
