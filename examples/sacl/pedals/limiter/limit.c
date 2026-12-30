/* SPDX-License-Identifier: GPL-2.0-only
 *
 * limit.c - a limiter for LeptOS SACL: nothing gets louder than the
 * ceiling, not one sample, and without the crackle of cutting it off. It
 * sees 1.5 ms ahead, so the sound comes out that much later. Under the
 * ceiling it changes not a bit.
 *
 * How: each frame needs some gain (1, or less if it is too loud). The least
 * of those over the time it sees, let up slowly, then averaged over the
 * same time, is never more than what the frame that leaves needs.
 */
#include <math.h>
#include <stdlib.h>
#include "sacl_effect.h"

#define AHEAD 0.0015f           /* seconds */
#define ONE   (1u << 30)        /* gains are whole numbers: sums stay exact */
#define GLIDE 0.005f

enum { P_CEILING, P_DRIVE, P_RELEASE, P_BYPASS, P_REDUCTION, P_COUNT };
static const char *const bypass[] = { "On", "Bypassed" };
static const struct sacl_param params[P_COUNT] = {
    { "ceiling", "Ceiling", "dB", -20, 0, -0.3f, 0, 0 },
    { "drive", "Drive", "dB", 0, 24, 0, 0, 0 },
    { "release", "Release", "ms", 10, 1000, 80, 0, 0 },
    { "bypass", "Effect", "", 0, 1, 0, SACL_SWITCH | SACL_WHOLE, bypass },
    { "reduction", "Turned down", "dB", 0, 30, 0, SACL_OUTPUT, 0 },
};

struct limit {
    float rate;
    uint32_t channels, n, at, now;      /* n: frames it sees; now: frame number */
    float want[P_COUNT];
    float ceiling, up, drive;
    uint32_t gain, quiet;
    uint64_t sum;
    uint32_t first, held;               /* of `least` */
    float *sound;                       /* n frames */
    uint32_t *old;                      /* the last n gains */
    struct { uint32_t when, gain; } *least;     /* falling candidates, a ring */
};

static void work_out(struct limit *l)
{
    l->ceiling = powf(10, l->want[P_CEILING] / 20);
    l->up = 1 - expf(-1000 / (l->want[P_RELEASE] * l->rate));
}

static void destroy(void *fx)
{
    struct limit *l = fx;
    free(l->sound);
    free(l->old);
    free(l->least);
    free(l);
}

static void *create(uint32_t rate, uint32_t channels)
{
    if (rate < 4000 || rate > 192000 || channels < 1 || channels > 2) return 0;
    struct limit *l = calloc(1, sizeof *l);
    if (!l) return 0;
    l->rate = (float)rate;
    l->channels = channels;
    l->n = (uint32_t)(AHEAD * l->rate) + 1;
    l->sound = calloc((size_t)l->n * channels, sizeof *l->sound);
    l->old = calloc(l->n, sizeof *l->old);
    l->least = calloc(l->n, sizeof *l->least);
    if (!l->sound || !l->old || !l->least) { destroy(l); return 0; }
    for (uint32_t i = 0; i < l->n; i++) l->old[i] = ONE;
    l->sum = (uint64_t)l->n * ONE;
    l->gain = ONE;
    l->drive = 1;
    l->quiet = l->n;
    for (int i = 0; i < P_COUNT; i++) l->want[i] = params[i].def;
    work_out(l);
    return l;
}

static void set(void *fx, uint32_t param, float v)
{
    struct limit *l = fx;
    if (param >= P_REDUCTION || v != v) return;
    if (v < params[param].min) v = params[param].min;
    if (v > params[param].max) v = params[param].max;
    l->want[param] = param == P_BYPASS ? (float)(v >= 0.5f) : v;
    work_out(l);
}

static float get(void *fx, uint32_t param)
{
    struct limit *l = fx;
    if (param != P_REDUCTION) return param < P_COUNT ? l->want[param] : 0;
    float g = (float)((double)l->sum / l->n / ONE);
    return g >= 1 ? 0 : g < 0.0316f ? 30 : fminf(-20 * log10f(g), 30);
}

static void process(void *fx, float *x, uint32_t count)
{
    struct limit *l = fx;
    const uint32_t ch = l->channels, n = l->n;
    const int bypassed = l->want[P_BYPASS] != 0;
    const float drive = bypassed ? 1 : powf(10, l->want[P_DRIVE] / 20), glide = (drive + 1) / (GLIDE * l->rate);
    for (; count--; x += ch, l->now++) {
        float top = 0;
        if (l->drive != drive) l->drive = l->drive < drive ? fminf(l->drive + glide, drive) : fmaxf(l->drive - glide, drive);
        for (uint32_t c = 0; c < ch; c++) {
            if (!(fabsf(x[c]) < 1e6f)) x[c] = 0;
            if (l->drive != 1) x[c] *= l->drive;
            top = fmaxf(top, fabsf(x[c]));
        }
        const int off = bypassed && l->drive == 1;      /* it lets go once the drive is out */
        l->quiet = top != 0 ? 0 : l->quiet < n ? l->quiet + 1 : n;
        uint32_t need = off || top <= l->ceiling ? ONE : (uint32_t)(l->ceiling / top * (float)ONE);
        /* The least of the last n. */
        if (l->held && l->now - l->least[l->first].when >= n) { l->first = (l->first + 1) % n; l->held--; }
        while (l->held && l->least[(l->first + l->held - 1) % n].gain >= need) l->held--;
        l->least[(l->first + l->held) % n].when = l->now;
        l->least[(l->first + l->held++) % n].gain = need;
        uint32_t least = l->least[l->first].gain, up = l->gain;
        if (up < ONE) {
            up += (uint32_t)((float)(ONE - up) * (off ? fmaxf(l->up, 100 / l->rate) : l->up)) + 1;
            if (up > ONE - ONE / 10000) up = ONE;
        }
        l->gain = up < least ? up : least;
        l->sum += l->gain;
        l->sum -= l->old[l->at];
        l->old[l->at] = l->gain;
        /* In with this frame, out with the one n - 1 before it. */
        float *s = &l->sound[l->at * ch];
        for (uint32_t c = 0; c < ch; c++) s[c] = x[c];
        if (++l->at == n) l->at = 0;
        s = &l->sound[l->at * ch];
        if (l->sum == (uint64_t)n * ONE) for (uint32_t c = 0; c < ch; c++) x[c] = s[c];
        else {
            float g = (float)((double)l->sum / n / ONE);
            for (uint32_t c = 0; c < ch; c++) x[c] = s[c] * g;
        }
        /* Rounding, or a ceiling that has just come down. */
        if (!off) for (uint32_t c = 0; c < ch; c++) x[c] = x[c] > l->ceiling ? l->ceiling : x[c] < -l->ceiling ? -l->ceiling : x[c];
    }
}

static uint32_t latency(void *fx) { return ((struct limit *)fx)->n - 1; }
static uint32_t tail(void *fx) { struct limit *l = fx; return l->quiet >= l->n - 1 ? 0 : l->n - 1 - l->quiet; }

const struct sacl_effect *sacl_effect_entry(void)
{
    static const struct sacl_effect limit = {
        SACL_EFFECT_API, "limit", "Limiter", params, P_COUNT,
        create, destroy, set, get, process, latency, tail, 0, 0, 0, 0,
    };
    return &limit;
}
