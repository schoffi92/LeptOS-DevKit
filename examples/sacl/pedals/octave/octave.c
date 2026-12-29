/* SPDX-License-Identifier: GPL-2.0-only
 *
 * octave.c - the notes higher or lower, by octaves and by semitones, for
 * LeptOS SACL.
 *
 * It keeps the last tenths of a second, and reads them faster or slower
 * than they came. So the place it reads runs into the newest sound, or
 * falls behind: then it jumps, back or ahead, to where the wave looks most
 * the same, and fades from one place to the other. What comes out is up to
 * some 40 ms late.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "sacl_effect.h"

#define MOST_SEMITONES 24
#define FADE_MS        8        /* from one place to the other; less if far up */
#define JUMP_MIN_MS    4
#define JUMP_MAX_MS    32       /* more than one wave of 40 Hz */
#define STAGES         4        /* of the lowpass: two orders each */
#define LOOK_MS        10       /* how much is compared */

enum { P_OCTAVE, P_NOTES, P_SHIFTED, P_ORIGINAL, P_COUNT };
static const char *const octaves[] = { "2 down", "1 down", "Same", "1 up", "2 up" };
static const struct sacl_param params[P_COUNT] = {
    { "octave", "Octave", "", -2, 2, 0, SACL_SWITCH | SACL_WHOLE, octaves },
    { "notes", "Semitones", "", -12, 12, 0, SACL_WHOLE, 0 },
    { "shifted", "Shifted", "", 0, 1, 1, 0, 0 },
    { "original", "Original", "", 0, 1, 0, 0, 0 },
};

struct lowpass { float b0, b1, b2, a1, a2, z[2][2]; };

struct octave {
    uint32_t rate, channels, mask, at;  /* at: where the next frame goes */
    float *ring;
    float value[P_COUNT];
    int semitones;
    double ratio;
    double late, old;           /* frames behind `at`, both places */
    uint32_t fade, fading;      /* frames, and how many are left */
    uint32_t jump_min, jump_max, look;
    float shifted, original, amount, glide;     /* amount: 0 is untouched */
    struct lowpass low[STAGES];
    int filtered;
    uint32_t quiet;             /* frames since something came in */
};

static void destroy(void *fx)
{
    struct octave *o = fx;
    if (!o) return;
    free(o->ring);
    free(o);
}

static void *create(uint32_t rate, uint32_t channels)
{
    uint32_t size = 1;
    if (rate < 8000 || rate > 192000 || channels < 1 || channels > 2) return 0;
    struct octave *o = calloc(1, sizeof *o);
    if (!o) return 0;
    while (size < rate / 5) size *= 2;
    o->rate = rate;
    o->channels = channels;
    o->mask = size - 1;
    o->fade = rate * FADE_MS / 1000;
    o->jump_min = rate * JUMP_MIN_MS / 1000;
    o->jump_max = rate * JUMP_MAX_MS / 1000;
    o->look = rate * LOOK_MS / 1000;
    o->value[P_SHIFTED] = o->shifted = 1;
    o->glide = 200.0f / (float)rate;    /* 5 ms */
    o->ratio = 1;
    o->late = o->fade;
    o->quiet = size;
    o->ring = calloc((size_t)size * channels, sizeof(float));
    if (!o->ring) { free(o); return 0; }
    return o;
}

static void set(void *fx, uint32_t param, float v)
{
    static const float q[STAGES] = { 0.5098f, 0.6013f, 0.9f, 2.5629f };    /* Butterworth */
    struct octave *o = fx;
    if (param >= P_COUNT || v != v) return;
    if (v < params[param].min) v = params[param].min;
    if (v > params[param].max) v = params[param].max;
    if (params[param].flags & SACL_WHOLE) v = floorf(v + 0.5f);
    o->value[param] = v;
    if (param > P_NOTES) return;
    int n = (int)(12 * o->value[P_OCTAVE] + o->value[P_NOTES]);
    if (n > MOST_SEMITONES) n = MOST_SEMITONES;
    if (n < -MOST_SEMITONES) n = -MOST_SEMITONES;
    if (n == o->semitones) return;
    o->semitones = n;
    if (n) o->ratio = pow(2, n / 12.0);         /* 0: as it was, to fade out */
    /* A fade uses up `fade * (ratio - 1)` frames: 8 ms of them at most, so
       that a jump can be longer than that. */
    uint32_t fade = o->rate * FADE_MS / 1000;
    if (o->ratio > 2) fade = (uint32_t)(fade / (o->ratio - 1));
    o->fading = o->fading * fade / o->fade;
    o->fade = fade;
    /* What would be over half the rate once it is higher: gone first. */
    o->filtered = n > 0;
    if (n > 0)
        for (int i = 0; i < STAGES; i++) {
            float w = (float)(2 * 3.141592653589793 * 0.42 / o->ratio), a = sinf(w) / (2 * q[i]), a0 = 1 + a;
            struct lowpass *l = &o->low[i];
            l->b0 = l->b2 = (1 - cosf(w)) / 2 / a0;
            l->b1 = (1 - cosf(w)) / a0;
            l->a1 = -2 * cosf(w) / a0;
            l->a2 = (1 - a) / a0;
        }
}

static float get(void *fx, uint32_t param)
{
    return param < P_COUNT ? ((struct octave *)fx)->value[param] : 0;
}

static float mono(const struct octave *o, uint32_t i)
{
    const float *f = &o->ring[(size_t)(i & o->mask) * o->channels];
    return o->channels > 1 ? f[0] + f[1] : f[0];
}

/* How alike the sound is around a and b, before them and what there is
   after, one frame in `every`: 1 is the same. */
static float alike(const struct octave *o, uint32_t a, uint32_t b, uint32_t before, uint32_t after, uint32_t every)
{
    float ab = 0, aa = 1e-9f, bb = 1e-9f;
    for (uint32_t i = 0; i < before + after; i += every) {
        float x = mono(o, a - before + i), y = mono(o, b - before + i);
        ab += x * y;
        aa += x * x;
        bb += y * y;
    }
    return ab / sqrtf(aa * bb);
}

/* Go to a place earlier (up) or later (down) that looks like this one. */
static void jump(struct octave *o, int earlier)
{
    uint32_t late = (uint32_t)o->late, here = o->at - late, best;
    uint32_t after = late < o->look / 2 ? late : o->look / 2, before = o->look - after;
    uint32_t every = o->rate / 12000 + 1, least = o->jump_min, most = o->jump_max;
    float like = -2;
    if (earlier) {      /* more than the fade uses up, or it never gets away */
        uint32_t used = (uint32_t)(o->fade * (o->ratio - 1)) + o->rate / 1000;
        if (least < used) least = used;
    } else {
        if (late < least + after + 4) return;
        if (most > late - after - 4) most = late - after - 4;
    }
    best = least;
    /* Roughly, then around the best exactly. Of equals, the first. */
    for (uint32_t j = least; j <= most; j += every) {
        float l = alike(o, here, earlier ? here - j : here + j, before, after, every);
        if (l > like + 0.002f) { like = l; best = j; }
    }
    uint32_t from = best > least + every ? best - every : least, to = best + every < most ? best + every : most;
    like = -2;
    for (uint32_t j = from; j <= to; j++) {
        float l = alike(o, here, earlier ? here - j : here + j, before, after, 1);
        if (l > like) { like = l; best = j; }
    }
    o->old = o->late;
    o->late += earlier ? (double)best : -(double)best;
    o->fading = o->fade;
}

/* The sound `late` frames ago, between two of them. */
static float heard(const struct octave *o, double late, uint32_t c)
{
    uint32_t whole = (uint32_t)late;
    float t = 1 - (float)(late - whole);
    uint32_t i = o->at - whole - 1;
    float a = o->ring[(size_t)((i - 1) & o->mask) * o->channels + c], b = o->ring[(size_t)(i & o->mask) * o->channels + c];
    float d = o->ring[(size_t)((i + 1) & o->mask) * o->channels + c], e = o->ring[(size_t)((i + 2) & o->mask) * o->channels + c];
    return b + 0.5f * t * (d - a + t * (2 * a - 5 * b + 4 * d - e + t * (3 * (b - d) + e - a)));
}

static float toward(float now, float goal, float step)
{
    if (now < goal) return now + step < goal ? now + step : goal;
    return now - step > goal ? now - step : goal;
}

static void process(void *fx, float *frame, uint32_t count)
{
    struct octave *o = fx;
    const uint32_t ch = o->channels;
    for (; count; count--, frame += ch) {
        int sound = 0;
        for (uint32_t c = 0; c < ch; c++) {
            float v = frame[c];
            if (!(v > -100 && v < 100)) v = 0;
            sound |= fabsf(v) > 1e-5f;
            if (o->filtered)
                for (int i = 0; i < STAGES; i++) {
                    struct lowpass *l = &o->low[i];
                    float y = l->b0 * v + l->z[c][0];
                    l->z[c][0] = l->b1 * v - l->a1 * y + l->z[c][1] + 1e-20f;
                    l->z[c][1] = l->b2 * v - l->a2 * y;
                    v = y;
                }
            o->ring[(size_t)(o->at & o->mask) * ch + c] = v;
        }
        o->at++;
        if (sound) o->quiet = 0;
        else if (o->quiet <= o->mask) o->quiet++;

        o->amount = toward(o->amount, o->semitones ? 1 : 0, o->glide);
        o->shifted = toward(o->shifted, o->value[P_SHIFTED], o->glide);
        o->original = toward(o->original, o->value[P_ORIGINAL], o->glide);

        /* So late at least that a whole fade fits before the newest. */
        double up = o->ratio > 1 ? o->ratio - 1 : 0, least = o->fade * up + 4;
        o->late += 1 - o->ratio;
        o->old += 1 - o->ratio;
        if (o->fading) o->fading--;
        if (!o->fading) {
            if (o->ratio > 1 && o->late < least) jump(o, 1);
            else if (o->ratio < 1 && o->late > o->jump_max + o->look / 2 + 8) jump(o, 0);
        }
        /* After a change of ratio in the middle of a fade. */
        if (o->late < 3) o->late = 3;
        if (o->old < 3) o->old = 3;
        if (o->late > o->mask / 2) o->late = o->mask / 2;
        if (o->old > o->mask / 2) o->old = o->mask / 2;

        for (uint32_t c = 0; c < ch; c++) {
            float in = frame[c], wet = in;
            if (o->amount > 0) {
                wet = heard(o, o->late, c);
                if (o->fading) {
                    float g = (float)o->fading / (float)o->fade;
                    wet += g * (heard(o, o->old, c) - wet);
                }
                if (o->amount < 1) wet = in + o->amount * (wet - in);
            }
            frame[c] = wet * o->shifted + in * o->original;
        }
    }
}

static uint32_t tail(void *fx)
{
    const struct octave *o = fx;
    uint32_t most = o->mask / 2;
    return o->amount > 0 && o->quiet < most ? most - o->quiet : 0;
}

const struct sacl_effect *sacl_effect_entry(void)
{
    static const struct sacl_effect octave = {
        SACL_EFFECT_API, "octave", "Octave Shifter", params, P_COUNT,
        create, destroy, set, get, process, 0, tail, 0, 0, 0, 0,
    };
    return &octave;
}
