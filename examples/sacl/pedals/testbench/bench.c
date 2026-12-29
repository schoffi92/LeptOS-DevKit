/* SPDX-License-Identifier: GPL-2.0-only
 *
 * bench.c - test sounds and meters, for LeptOS SACL.
 *
 * It measures what comes in, always. Then it lets it through untouched, or
 * puts a test sound in its place.
 */
#include <math.h>
#include <stdlib.h>
#include "sacl_effect.h"

#define SWEEP_S    10       /* 20 Hz to 20 kHz, then again */
#define FALL_DB_S  20       /* how fast a peak comes down */
#define FADE_MS    5
#define SILENCE_DB (-96)
#define TWO_PI     6.283185307179586

enum { THROUGH, TONE, SWEEP, NOISE, CLICKS };
enum { P_SOURCE, P_FREQUENCY, P_LEVEL, P_RESET, P_LEFT, P_RIGHT, P_CLIPPED, P_COUNT };

static const char *const sources[] = { "Through", "Tone", "Sweep", "Noise", "Clicks" };
static const char *const no_yes[] = { "No", "Yes" };
static const struct sacl_param params[P_COUNT] = {
    { "source", "Sound", "", 0, 4, THROUGH, SACL_SWITCH | SACL_WHOLE, sources },
    { "frequency", "Frequency", "Hz", 20, 20000, 1000, 0, 0 },
    { "level", "Level", "dB", -60, 0, -12, 0, 0 },
    { "reset", "Reset", "", 0, 1, 0, SACL_TRIGGER, 0 },
    { "left", "Left peak", "dB", SILENCE_DB, 24, SILENCE_DB, SACL_OUTPUT, 0 },
    { "right", "Right peak", "dB", SILENCE_DB, 24, SILENCE_DB, SACL_OUTPUT, 0 },
    { "clipped", "Clipped", "", 0, 1, 0, SACL_OUTPUT | SACL_SWITCH, no_yes },
};

struct bench {
    uint32_t rate, channels;
    int wanted, source;         /* the one playing, while it fades out */
    float mix, fade;            /* 0: not there, 1: all there */
    float hz, level_db, level;
    double phase;               /* 0..1 */
    uint32_t t;                 /* frames into the sweep, or since a click */
    uint32_t random;
    float peak[2], fall;
    int clipped;
};

static void *create(uint32_t rate, uint32_t channels)
{
    if (rate < 4000 || channels < 1 || channels > 2) return 0;
    struct bench *b = calloc(1, sizeof *b);
    if (!b) return 0;
    b->rate = rate;
    b->channels = channels;
    b->mix = 1;
    b->fade = 1000.0f / (FADE_MS * (float)rate);
    b->hz = params[P_FREQUENCY].def;
    b->level_db = params[P_LEVEL].def;
    b->level = powf(10, b->level_db / 20);
    b->random = 1;
    b->fall = powf(10, -(float)FALL_DB_S / 20 / (float)rate);
    return b;
}

static void destroy(void *fx) { free(fx); }

static void set(void *fx, uint32_t param, float v)
{
    struct bench *b = fx;
    if (param >= P_LEFT || v != v) return;
    if (v < params[param].min) v = params[param].min;
    if (v > params[param].max) v = params[param].max;
    switch (param) {
    case P_SOURCE: b->wanted = (int)(v + 0.5f); break;
    case P_FREQUENCY: b->hz = v; break;
    case P_LEVEL: b->level_db = v; b->level = powf(10, v / 20); break;
    case P_RESET:
        if (v >= 0.5f) b->peak[0] = b->peak[1] = 0, b->clipped = 0;
        break;
    }
}

static float get(void *fx, uint32_t param)
{
    const struct bench *b = fx;
    switch (param) {
    case P_SOURCE: return (float)b->wanted;
    case P_FREQUENCY: return b->hz;
    case P_LEVEL: return b->level_db;
    case P_LEFT:
    case P_RIGHT: {
        float p = b->peak[param == P_RIGHT && b->channels > 1], db;
        if (!(p > 0)) return SILENCE_DB;
        db = 20 * log10f(p);
        return db < SILENCE_DB ? SILENCE_DB : db > 24 ? 24 : db;
    }
    case P_CLIPPED: return (float)b->clipped;
    }
    return 0;
}

static float next(struct bench *b)
{
    double hz = b->hz, top = b->rate * 0.45;    /* over half the rate: none */
    float s = 0;
    switch (b->source) {
    case SWEEP:
        hz = 20 * pow(1000, (double)b->t / ((double)b->rate * SWEEP_S));
        if (++b->t >= b->rate * SWEEP_S) b->t = 0;
        /* fall through */
    case TONE:
        s = hz < top ? (float)sin(b->phase * TWO_PI) : 0;
        b->phase += hz / b->rate;
        b->phase -= (int)b->phase;
        break;
    case NOISE:
        b->random ^= b->random << 13;
        b->random ^= b->random >> 17;
        b->random ^= b->random << 5;
        s = (float)(int32_t)b->random / 2147483648.0f;
        break;
    case CLICKS:                                /* one sample, every second */
        s = b->t == 0;
        if (++b->t >= b->rate) b->t = 0;
        break;
    }
    return s * b->level;
}

static void process(void *fx, float *frame, uint32_t count)
{
    struct bench *b = fx;
    for (; count; count--, frame += b->channels) {
        for (uint32_t c = 0; c < b->channels; c++) {
            float a = fabsf(frame[c]);
            b->peak[c] *= b->fall;
            if (a > b->peak[c]) b->peak[c] = a;
            if (a >= 1) b->clipped = 1;
        }
        if (b->source != b->wanted) {
            b->mix -= b->fade;
            if (b->mix <= 0) {
                b->mix = 0;
                b->source = b->wanted;
                b->t = 0;
                b->phase = 0;
            }
        } else if (b->mix < 1) {
            /* A click is over before a fade is: whole from the start. */
            b->mix = b->source == CLICKS || b->mix + b->fade > 1 ? 1 : b->mix + b->fade;
        }
        if (b->source != THROUGH) {
            float s = next(b) * b->mix;
            for (uint32_t c = 0; c < b->channels; c++) frame[c] = s;
        } else if (b->mix < 1) {
            for (uint32_t c = 0; c < b->channels; c++) frame[c] *= b->mix;
        }
    }
}

static uint32_t tail(void *fx)
{
    const struct bench *b = fx;
    return b->source != THROUGH || b->wanted != THROUGH ? SACL_FOREVER : 0;
}

const struct sacl_effect *sacl_effect_entry(void)
{
    static const struct sacl_effect bench = {
        SACL_EFFECT_API, "bench", "Test Bench", params, P_COUNT,
        create, destroy, set, get, process, 0, tail, 0, 0, 0, 0,
    };
    return &bench;
}
