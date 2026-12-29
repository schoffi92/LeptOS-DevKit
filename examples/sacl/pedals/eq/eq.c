/* SPDX-License-Identifier: GPL-2.0-only
 *
 * eq.c - an equalizer with eight sliders, an octave apart, for LeptOS SACL.
 * A slider in the middle does nothing at all: with all of them there, not
 * a bit changes.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "sacl_effect.h"

#define BANDS     8
#define WIDTH_Q   1.2f          /* neighbours meet about halfway down */
#define STEP      32            /* frames between two steps of a moved slider */
#define DB_PER_S  400.0f

enum { P_LEVEL = BANDS, P_BYPASS, P_COUNT };
static const char *const bypass[] = { "On", "Bypassed" };
#define BAND(id, name) { id, name, "dB", -15, 15, 0, 0, 0 }
static const struct sacl_param params[P_COUNT] = {
    BAND("hz63", "63"), BAND("hz125", "125"), BAND("hz250", "250"), BAND("hz500", "500"),
    BAND("hz1k", "1k"), BAND("hz2k", "2k"), BAND("hz4k", "4k"), BAND("hz8k", "8k"),
    BAND("level", "Level"),
    { "bypass", "Effect", "", 0, 1, 0, SACL_SWITCH | SACL_WHOLE, bypass },
};
static const float centre[BANDS] = { 63, 125, 250, 500, 1000, 2000, 4000, 8000 };

struct band { float b0, b1, b2, a1, a2, z[2][2]; };

struct eq {
    uint32_t rate, channels, left;      /* frames until the next step */
    float step;                         /* dB */
    float want[P_COUNT];
    float db[P_LEVEL + 1];              /* where each is by now */
    float level, level_step;
    struct band band[BANDS];
};

static void *create(uint32_t rate, uint32_t channels)
{
    if (rate < 4000 || rate > 192000 || channels < 1 || channels > 2) return 0;
    struct eq *e = calloc(1, sizeof *e);
    if (!e) return 0;
    e->rate = rate;
    e->channels = channels;
    e->step = DB_PER_S * STEP / (float)rate;
    e->level = 1;
    return e;
}

static void destroy(void *fx) { free(fx); }

static void set(void *fx, uint32_t param, float v)
{
    struct eq *e = fx;
    if (param >= P_COUNT || v != v) return;
    if (v < params[param].min) v = params[param].min;
    if (v > params[param].max) v = params[param].max;
    e->want[param] = param == P_BYPASS ? (float)(v >= 0.5f) : v;
}

static float get(void *fx, uint32_t param)
{
    return param < P_COUNT ? ((struct eq *)fx)->want[param] : 0;
}

/* The peaking filter of the Audio EQ Cookbook. */
static void tune(struct band *b, float hz, float db, float rate)
{
    float a = powf(10, db / 40), w = 6.2831853f * hz / rate, s = sinf(w) / (2 * WIDTH_Q), d = 1 + s / a;
    b->b0 = (1 + s * a) / d;
    b->b1 = b->a1 = -2 * cosf(w) / d;
    b->b2 = (1 - s * a) / d;
    b->a2 = (1 - s / a) / d;
}

static void move(struct eq *e)
{
    for (int i = 0; i <= P_LEVEL; i++) {
        float goal = e->want[P_BYPASS] != 0 ? 0 : e->want[i], was = e->db[i];
        if (was == goal) {
            if (i == P_LEVEL) { e->level = goal == 0 ? 1 : powf(10, goal / 20); e->level_step = 0; }
            continue;
        }
        e->db[i] = was < goal ? (was + e->step < goal ? was + e->step : goal) : (was - e->step > goal ? was - e->step : goal);
        if (i == P_LEVEL) {
            e->level = powf(10, was / 20);
            e->level_step = (powf(10, e->db[i] / 20) - e->level) / STEP;
        } else if (centre[i] < 0.45f * (float)e->rate) {
            tune(&e->band[i], centre[i], e->db[i], (float)e->rate);
            if (e->db[i] == 0) memset(e->band[i].z, 0, sizeof e->band[i].z);
        }
    }
}

static void process(void *fx, float *frame, uint32_t count)
{
    struct eq *e = fx;
    const uint32_t ch = e->channels;
    while (count) {
        if (!e->left) { move(e); e->left = STEP; }
        uint32_t n = count < e->left ? count : e->left;
        for (int i = 0; i < BANDS; i++) {
            struct band *b = &e->band[i];
            if (e->db[i] == 0 || centre[i] >= 0.45f * (float)e->rate) continue;
            for (uint32_t c = 0; c < ch; c++) {
                float z1 = b->z[c][0], z2 = b->z[c][1];
                for (uint32_t k = 0; k < n; k++) {
                    float x = frame[k * ch + c], y = b->b0 * x + z1;
                    z1 = b->b1 * x - b->a1 * y + z2;
                    z2 = b->b2 * x - b->a2 * y;
                    frame[k * ch + c] = y;
                }
                /* A bad number would stay for ever; tiny ones are slow. */
                if (!(fabsf(z1) < 1e6f) || !(fabsf(z2) < 1e6f)) z1 = z2 = 0;
                if (fabsf(z1) < 1e-15f && fabsf(z2) < 1e-15f) z1 = z2 = 0;
                b->z[c][0] = z1;
                b->z[c][1] = z2;
            }
        }
        if (e->level != 1 || e->level_step != 0)
            for (uint32_t k = 0; k < n; k++, e->level += e->level_step)
                for (uint32_t c = 0; c < ch; c++) frame[k * ch + c] *= e->level;
        frame += n * ch;
        count -= n;
        e->left -= n;
    }
}

const struct sacl_effect *sacl_effect_entry(void)
{
    static const struct sacl_effect eq = {
        SACL_EFFECT_API, "eq", "Equalizer", params, P_COUNT,
        create, destroy, set, get, process, 0, 0, 0, 0, 0, 0,
    };
    return &eq;
}
