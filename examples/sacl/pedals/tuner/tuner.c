/* SPDX-License-Identifier: GPL-2.0-only
 *
 * tuner.c - which note is played, and how far off, for LeptOS SACL.
 *
 * It compares the sound with itself a little later (McLeod's normalised
 * square difference): where it fits again, that is the period. Then it looks
 * at many periods later, which makes the answer that many times finer. Seven
 * octaves, from A0 (27.5 Hz). The work is spread evenly over the sound, so
 * no block takes long.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "sacl_effect.h"

#define WORK_RATE  12000        /* the sound is made about this slow first */
#define LOWEST_HZ  26
#define HIGHEST_HZ 3600
#define IN_TUNE    3            /* cents: a hundredth of a semitone each */

enum { P_REFERENCE, P_MUTE, P_NOTE, P_OCTAVE, P_CENTS, P_HZ, P_FLAT, P_IN_TUNE, P_SHARP, P_COUNT };

static const char *const notes[] = { "-", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static const char *const octaves[] = { "-", "0", "1", "2", "3", "4", "5", "6", "7", "8" };
static const char *const mute[] = { "On", "Muted" };
static const char *const no_yes[] = { "No", "Yes" };
static const struct sacl_param params[P_COUNT] = {
    { "reference", "A is", "Hz", 415, 466, 440, 0, 0 },
    { "mute", "Sound", "", 0, 1, 0, SACL_SWITCH | SACL_WHOLE, mute },
    { "note", "Note", "", 0, 12, 0, SACL_OUTPUT | SACL_SWITCH, notes },
    { "octave", "Octave", "", 0, 9, 0, SACL_OUTPUT | SACL_SWITCH, octaves },
    { "cents", "Off by", "cents", -50, 50, 0, SACL_OUTPUT, 0 },
    { "frequency", "Frequency", "Hz", 0, 4000, 0, SACL_OUTPUT, 0 },
    { "flat", "Flat", "", 0, 1, 0, SACL_OUTPUT | SACL_SWITCH, no_yes },
    { "intune", "In tune", "", 0, 1, 0, SACL_OUTPUT | SACL_SWITCH, no_yes },
    { "sharp", "Sharp", "", 0, 1, 0, SACL_OUTPUT | SACL_SWITCH, no_yes },
};

struct lowpass { float b0, b1, b2, a1, a2, z1, z2; };

struct tuner {
    uint32_t channels, every;   /* one of `every` frames is kept */
    float rate;                 /* of what is kept */
    struct lowpass low[2];
    uint32_t skip;
    uint32_t window, lags;
    float *ring;                /* the last window + lags kept */
    uint32_t at, size;
    float *x, *fit;             /* the piece looked at; how well each lag fits */
    uint32_t lag;               /* the next to work out; > lags: none */
    double energy;
    uint32_t fresh;             /* kept since the last piece */
    float reference, gain, fade;
    int muted;
    float hz;                   /* 0: no note */
    int misses;
};

static void destroy(void *fx)
{
    struct tuner *t = fx;
    if (!t) return;
    free(t->ring);
    free(t->x);
    free(t->fit);
    free(t);
}

static void *create(uint32_t rate, uint32_t channels)
{
    static const float q[2] = { 0.5412f, 1.3066f };     /* Butterworth, 4th order */
    if (rate < 8000 || rate > 192000 || channels < 1 || channels > 2) return 0;
    struct tuner *t = calloc(1, sizeof *t);
    if (!t) return 0;
    t->channels = channels;
    t->every = rate / WORK_RATE ? rate / WORK_RATE : 1;
    t->rate = (float)rate / (float)t->every;
    for (int i = 0; i < 2; i++) {
        float w = (float)(2 * 3.141592653589793 * 0.36 / t->every), a = sinf(w) / (2 * q[i]), a0 = 1 + a;
        t->low[i].b0 = t->low[i].b2 = (1 - cosf(w)) / 2 / a0;
        t->low[i].b1 = (1 - cosf(w)) / a0;
        t->low[i].a1 = -2 * cosf(w) / a0;
        t->low[i].a2 = (1 - a) / a0;
    }
    t->window = (uint32_t)(t->rate / 12);
    t->lags = (uint32_t)(t->rate / LOWEST_HZ) + 2;
    t->size = t->window + t->lags;
    t->ring = calloc(t->size, sizeof(float));
    t->x = calloc(t->size, sizeof(float));
    t->fit = calloc(t->lags + 1, sizeof(float));
    if (!t->ring || !t->x || !t->fit) { destroy(t); return 0; }
    t->lag = t->lags + 1;
    t->reference = params[P_REFERENCE].def;
    t->gain = 1;
    t->fade = 200.0f / (float)rate;     /* 5 ms */
    return t;
}

static void set(void *fx, uint32_t param, float v)
{
    struct tuner *t = fx;
    if (param > P_MUTE || v != v) return;
    if (v < params[param].min) v = params[param].min;
    if (v > params[param].max) v = params[param].max;
    if (param == P_REFERENCE) t->reference = v;
    else t->muted = v >= 0.5f;
}

static float get(void *fx, uint32_t param)
{
    const struct tuner *t = fx;
    if (param == P_REFERENCE) return t->reference;
    if (param == P_MUTE) return (float)t->muted;
    if (!(t->hz > 0) || param >= P_COUNT) return 0;
    float key = 69 + 12 * log2f(t->hz / t->reference);  /* as MIDI: C4 is 60 */
    int nearest = (int)floorf(key + 0.5f), octave = nearest / 12 - 1;
    float cents = 100 * (key - (float)nearest);
    switch (param) {
    case P_NOTE: return (float)(nearest % 12 + 1);
    case P_OCTAVE: return (float)(octave < 0 ? 0 : octave > 8 ? 9 : octave + 1);
    case P_CENTS: return cents;
    case P_HZ: return t->hz;
    case P_FLAT: return cents < -IN_TUNE;
    case P_IN_TUNE: return cents >= -IN_TUNE && cents <= IN_TUNE;
    case P_SHARP: return cents > IN_TUNE;
    }
    return 0;
}

/* The top near lag i, between the lags. */
static float top(const float *fit, uint32_t i)
{
    float a = fit[i - 1], b = fit[i], c = fit[i + 1], d = a - 2 * b + c;
    return (float)i + (d < 0 ? 0.5f * (a - c) / d : 0);
}

/* And how high it is: with harmonics it is narrow, and a lag beside it can
   be much lower. */
static float height(const float *fit, uint32_t i)
{
    return fit[i] - 0.25f * (fit[i - 1] - fit[i + 1]) * (top(fit, i) - (float)i);
}

static void decide(struct tuner *t)
{
    const float *fit = t->fit;
    uint32_t i = 1, best = 0, last = t->lags - 1, first = (uint32_t)(t->rate / HIGHEST_HZ);
    float most = 0, hz = 0;

    /* Past the first dip, the first top nearly as good as the best. */
    while (i < last && fit[i] > 0) i++;
    if (first > i) i = first;
    if (i < 2) i = 2;
    for (uint32_t k = i; k < last; k++)
        if (fit[k] >= fit[k - 1] && fit[k] >= fit[k + 1] && height(fit, k) > most) most = height(fit, k);
    if (most > 0.85f)
        for (uint32_t k = i; k < last && !best; k++)
            if (fit[k] >= fit[k - 1] && fit[k] >= fit[k + 1] && height(fit, k) >= 0.9f * most) best = k;
    if (best) {
        float period = top(fit, best);
        /* 2, 4, 8... periods later, while it still fits. */
        for (uint32_t n = 2; (float)n * period < (float)last - 2; n *= 2) {
            uint32_t k = (uint32_t)((float)n * period + 0.5f);
            if (fit[k + 1] > fit[k]) k++;
            else if (fit[k - 1] > fit[k]) k--;
            if (fit[k] < 0.8f * fit[best] || fit[k] < fit[k - 1] || fit[k] < fit[k + 1]) break;
            period = top(fit, k) / (float)n;
        }
        hz = t->rate / period;
    }
    if (!(hz > 0)) {
        if (++t->misses >= 3) t->hz = 0;        /* a string fading: hold on a bit */
        return;
    }
    t->misses = 0;
    /* Steady the needle, but follow a new note at once. */
    if (t->hz > 0 && fabsf(hz / t->hz - 1) < 0.02f) t->hz += 0.35f * (hz - t->hz);
    else t->hz = hz;
}

/* One lag. The energy of both pieces goes along. */
static void compare(struct tuner *t)
{
    const float *x = t->x;
    const uint32_t w = t->window, lag = t->lag;
    float sum = 0;
    if (lag) t->energy += (double)x[lag + w - 1] * x[lag + w - 1] - (double)x[lag - 1] * x[lag - 1];
    for (uint32_t i = 0; i < w; i++) sum += x[i] * x[i + lag];
    if (!lag) t->energy = 2 * (double)sum;
    t->fit[lag] = t->energy > 1e-9 ? 2 * sum / (float)t->energy : 0;
    if (!lag && sum / (float)w < 1e-6f) {       /* under -60 dB: too quiet */
        memset(t->fit, 0, (t->lags + 1) * sizeof(float));
        t->lag = t->lags;
    }
    if (t->lag++ == t->lags) decide(t);
}

static void keep(struct tuner *t, float v)
{
    t->ring[t->at] = v;
    if (++t->at == t->size) t->at = 0;
    t->fresh++;
    /* Ten times a second a new piece; its lags one after another until the
       next: here, so with the sound, not all in one block. */
    if (t->lag > t->lags && t->fresh >= t->size / 2) {
        memcpy(t->x, t->ring + t->at, (t->size - t->at) * sizeof(float));
        memcpy(t->x + t->size - t->at, t->ring, t->at * sizeof(float));
        t->lag = 0;
        t->fresh = 0;
    } else if (t->lag <= t->lags) {
        compare(t);
    }
}

static void process(void *fx, float *frame, uint32_t count)
{
    struct tuner *t = fx;
    for (; count; count--, frame += t->channels) {
        float v = t->channels > 1 ? 0.5f * (frame[0] + frame[1]) : frame[0];
        if (!(v > -100 && v < 100)) v = 0;      /* one bad number stays in a filter */
        if (t->every > 1)
            for (int i = 0; i < 2; i++) {
                struct lowpass *f = &t->low[i];
                float y = f->b0 * v + f->z1;
                f->z1 = f->b1 * v - f->a1 * y + f->z2 + 1e-20f;
                f->z2 = f->b2 * v - f->a2 * y;
                v = y;
            }
        if (++t->skip == t->every) { t->skip = 0; keep(t, v); }

        if (t->muted && t->gain > 0) t->gain = t->gain > t->fade ? t->gain - t->fade : 0;
        if (!t->muted && t->gain < 1) t->gain = t->gain + t->fade < 1 ? t->gain + t->fade : 1;
        if (t->gain < 1) for (uint32_t c = 0; c < t->channels; c++) frame[c] *= t->gain;
    }
}

const struct sacl_effect *sacl_effect_entry(void)
{
    static const struct sacl_effect tuner = {
        SACL_EFFECT_API, "tuner", "Tuner", params, P_COUNT,
        create, destroy, set, get, process, 0, 0, 0, 0, 0, 0,
    };
    return &tuner;
}
