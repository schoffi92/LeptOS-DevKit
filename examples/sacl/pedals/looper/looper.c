/* SPDX-License-Identifier: GPL-2.0-only
 *
 * looper.c - a looper with four memory slots, for LeptOS SACL.
 *
 * Each slot is inactive (silent, but it keeps its loop), active (it plays)
 * or recording. The first recording sets how long the loop is, when it
 * ends; from then on every slot goes round together, and recordings start
 * where the loop is, so everything stays in time.
 *
 * A slot can also take a sound file. With no loop yet, the file sets the
 * length. Otherwise it goes in from the loop's start: as many times as it
 * fits evenly (to 2%), or else once, with silence after it, or cut.
 *
 * What a slot has can be saved: as it was recorded, without its volume.
 *
 * Nothing clicks: slots come and go over 5 ms, and a recording fades out
 * over what is there, which also joins the first loop's end to its start.
 */
#include <stdlib.h>
#include <string.h>
#include "sacl_effect.h"

/* What another thread may be writing. */
#ifdef __TINYC__
#define LOOK(v) (*(volatile uint32_t *)&(v))
#else
#define LOOK(v) __atomic_load_n(&(v), __ATOMIC_RELAXED)
#endif

#define SLOTS        4
#define MAX_SECONDS  30         /* of loop: 4 slots, 48 kHz stereo: 22 MiB */
#define MIN_MS       100        /* a shorter first recording goes on to here */
#define FADE_MS      5

enum { INACTIVE, ACTIVE, RECORDING };
enum {
    P_STATE = 0, P_VOLUME = SLOTS, P_CLEAR = 2 * SLOTS, P_FILLED = 3 * SLOTS,
    P_FILE = 4 * SLOTS, P_SAVE = 5 * SLOTS, P_OVERDUB = 6 * SLOTS, P_DRY, P_POSITION, P_LENGTH, P_COUNT
};

static const char *const states[] = { "Inactive", "Active", "Recording" };
static const char *const off_on[] = { "Off", "On" };

#define EACH(id, name, unit, min, max, def, flags, choices)     \
    { id "1", name " 1", unit, min, max, def, flags, choices }, \
    { id "2", name " 2", unit, min, max, def, flags, choices }, \
    { id "3", name " 3", unit, min, max, def, flags, choices }, \
    { id "4", name " 4", unit, min, max, def, flags, choices }

static const struct sacl_param params[] = {
    EACH("slot", "Slot", "", 0, 2, INACTIVE, SACL_SWITCH | SACL_WHOLE | SACL_LIVE, states),
    EACH("volume", "Volume", "", 0, 1.5f, 1, 0, 0),
    EACH("clear", "Clear", "", 0, 1, 0, SACL_TRIGGER, 0),
    EACH("filled", "Has a loop", "", 0, 1, 0, SACL_OUTPUT | SACL_SWITCH, off_on),
    EACH("file", "Sound file", "s", 0, MAX_SECONDS, 0, SACL_FILE, 0),
    EACH("save", "Save", "", 0, 1, 0, SACL_SAVE, 0),
    { "overdub", "Overdub", "", 0, 1, 0, SACL_SWITCH | SACL_WHOLE, off_on },
    { "dry", "Direct sound", "", 0, 1, 1, 0, 0 },
    { "position", "Position", "", 0, 1, 0, SACL_OUTPUT, 0 },
    { "length", "Loop length", "s", 0, MAX_SECONDS, 0, SACL_OUTPUT, 0 },
};
_Static_assert(sizeof params / sizeof *params == P_COUNT, "a name for each");

/* A sound file, ready to be a slot's: and what the slot had, after that. */
struct sound {
    int16_t *data;              /* room for a whole loop, as each slot has */
    uint32_t length;            /* the loop it was made for, or makes */
};

struct slot {
    int16_t *data;
    int state;
    int filled;                 /* it holds a loop, or part of one */
    int clearing;               /* clear() once it has faded out */
    struct sound *next;         /* to take, once it has faded out */
    uint32_t stale;             /* frames still to wipe, from here round */
    uint32_t version, saving;   /* other sound than when saving began? */
    float volume;
    float play, record;         /* how far it is faded in, 0..1 */
    float over;                 /* recording adds (1) or replaces (0) */
};

struct looper {
    struct slot slot[SLOTS];
    uint32_t channels, rate;
    uint32_t max, min;          /* frames */
    uint32_t length;            /* of the loop; 0: none yet */
    uint32_t pos;               /* in it, or in the first recording */
    int first;                  /* a first recording is going on */
    float fade;                 /* per frame */
    float dry;
    int overdub;
    struct sound *done[2 * SLOTS];      /* for collect() */
};

static void unload(void *loaded)
{
    struct sound *s = loaded;
    if (!s) return;
    free(s->data);
    free(s);
}

static void destroy(void *fx)
{
    struct looper *l = fx;
    if (!l) return;
    for (int i = 0; i < SLOTS; i++) {
        free(l->slot[i].data);
        unload(l->slot[i].next);
    }
    for (int i = 0; i < 2 * SLOTS; i++) unload(l->done[i]);
    free(l);
}

static void *create(uint32_t rate, uint32_t channels)
{
    if (rate < 4000 || rate > 192000 || channels < 1 || channels > 2) return 0;
    struct looper *l = calloc(1, sizeof *l);
    if (!l) return 0;
    l->rate = rate;
    l->channels = channels;
    l->max = rate * MAX_SECONDS;
    l->min = rate * MIN_MS / 1000;
    l->fade = 1000.0f / (FADE_MS * (float)rate);
    l->dry = 1;
    for (int i = 0; i < SLOTS; i++) {
        l->slot[i].volume = 1;
        l->slot[i].data = malloc((size_t)l->max * channels * sizeof(int16_t));
        if (!l->slot[i].data) { destroy(l); return 0; }
    }
    return l;
}

static int room(const struct looper *l)
{
    int n = 0;
    for (int i = 0; i < 2 * SLOTS; i++) n += !l->done[i];
    for (int i = 0; i < SLOTS; i++) n -= l->slot[i].next != 0;
    return n;
}

static void finished(struct looper *l, struct sound *s)
{
    for (int i = 0; i < 2 * SLOTS; i++)
        if (!l->done[i]) { l->done[i] = s; return; }
}

/* Forget a slot's loop. Wiping megabytes here would hold up the sound:
   process() wipes them as it passes. */
static void clear(struct looper *l, struct slot *s)
{
    s->clearing = 0;
    s->filled = 0;
    s->version++;
    s->play = s->record = 0;
    s->stale = l->length;
    for (int i = 0; i < SLOTS; i++)
        if (&l->slot[i] != s && (l->slot[i].filled || l->slot[i].record > 0)) return;
    l->length = l->pos = 0;             /* the last one: any length again */
    l->first = 0;
}

static void set(void *fx, uint32_t param, float v)
{
    struct looper *l = fx;
    if (param >= P_COUNT || (params[param].flags & (SACL_OUTPUT | SACL_FILE | SACL_SAVE)) || v != v) return;
    if (v < params[param].min) v = params[param].min;
    if (v > params[param].max) v = params[param].max;
    if (param < P_VOLUME) l->slot[param - P_STATE].state = (int)(v + 0.5f);
    else if (param < P_CLEAR) l->slot[param - P_VOLUME].volume = v;
    else if (param < P_FILLED) { 
        struct slot *s = &l->slot[param - P_CLEAR];
        if (v < 0.5f) return;
        s->state = INACTIVE;            /* and what is set next, after it */
        if (s->next) { finished(l, s->next); s->next = 0; }
        if (s->play > 0 || (s->record > 0 && l->length)) s->clearing = 1;
        else clear(l, s);
    }
    else if (param == P_OVERDUB) l->overdub = v >= 0.5f;
    else if (param == P_DRY) l->dry = v;
}

/* Not while it is changing. */
static int can_save(const struct slot *s)
{
    return s->filled && !s->clearing && !s->next && s->state != RECORDING && s->record <= 0;
}

static float get(void *fx, uint32_t param)
{
    const struct looper *l = fx;
    if (param < P_VOLUME) return (float)l->slot[param - P_STATE].state;
    if (param < P_CLEAR) return l->slot[param - P_VOLUME].volume;
    if (param < P_FILLED) return 0;
    if (param < P_FILE) {
        const struct slot *s = &l->slot[param - P_FILLED];
        return (float)(s->filled && !s->clearing);
    }
    if (param < P_SAVE) return 0;
    if (param < P_OVERDUB) return (float)can_save(&l->slot[param - P_SAVE]);
    if (param == P_OVERDUB) return (float)l->overdub;
    if (param == P_DRY) return l->dry;
    if (param == P_POSITION) return l->length ? (float)l->pos / (float)l->length : 0;
    if (param == P_LENGTH) return (float)(l->length ? l->length : l->first ? l->pos : 0) / (float)l->rate;
    return 0;
}

static float toward(float now, float goal, float step)
{
    if (now < goal) return now + step < goal ? now + step : goal;
    return now - step > goal ? now - step : goal;
}

static int16_t to16(float v)
{
    v *= 32767;
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    return (int16_t)(v < 0 ? v - 0.5f : v + 0.5f);
}

/* ---- Sound files ---------------------------------------------------- */

static void *load(void *fx, uint32_t param, const float *frames, uint32_t count)
{
    const struct looper *l = fx;
    const uint32_t ch = l->channels, fade = l->rate * FADE_MS / 1000;
    uint32_t loop = LOOK(l->length), times = 1, use;
    if (param < P_FILE || param >= P_FILE + SLOTS || !count) return 0;
    if (count > l->max) count = l->max;
    struct sound *s = calloc(1, sizeof *s);
    if (!s) return 0;
    /* Whole, though the file may be short: the slot records in it later. */
    s->data = malloc((size_t)l->max * ch * sizeof(int16_t));
    if (!s->data) { free(s); return 0; }
    s->length = loop ? loop : count < l->min ? l->min : count;
    memset(s->data, 0, (size_t)s->length * ch * sizeof(int16_t));

    if (loop && count < loop) {
        uint32_t n = (uint32_t)((double)loop / count + 0.5);
        double off = (double)n * count / loop - 1;
        if (off < 0.02 && off > -0.02) times = n;
    }
    for (uint32_t i = 0; i < times; i++) {
        uint32_t at = (uint32_t)((uint64_t)s->length * i / times);
        uint32_t end = (uint32_t)((uint64_t)s->length * (i + 1) / times);
        use = count < end - at ? count : end - at;
        for (uint32_t f = 0; f < use; f++) {
            /* A file that is the loop stays as it is; an end that is not
               its own, or has silence after it, is faded. */
            float g = count != end - at && use - f < fade ? (float)(use - f) / (float)fade : 1;
            for (uint32_t c = 0; c < ch; c++) s->data[(size_t)(at + f) * ch + c] = to16(frames[(size_t)f * ch + c] * g);
        }
    }
    return s;
}

static int install(void *fx, uint32_t param, void *loaded)
{
    struct looper *l = fx;
    struct sound *s = loaded;
    struct slot *t;
    if (param < P_FILE || param >= P_FILE + SLOTS || !s || l->first || room(l) < 2) return 0;
    if (l->length && l->length != s->length) return 0;
    t = &l->slot[param - P_FILE];
    if (t->next) finished(l, t->next);
    t->next = s;
    if (t->state == RECORDING) t->state = ACTIVE;
    return 1;
}

static void *collect(void *fx)
{
    struct looper *l = fx;
    for (int i = 0; i < 2 * SLOTS; i++)
        if (l->done[i]) { void *s = l->done[i]; l->done[i] = 0; return s; }
    return 0;
}

static uint32_t save(void *fx, uint32_t param, uint32_t from, float *frames, uint32_t count)
{
    struct looper *l = fx;
    const uint32_t ch = l->channels;
    if (param < P_SAVE || param >= P_SAVE + SLOTS) return 0;
    struct slot *s = &l->slot[param - P_SAVE];
    if (!from) s->saving = s->version;
    if (!can_save(s) || !l->length) return from ? SACL_CHANGED : 0;
    if (s->saving != s->version) return SACL_CHANGED;
    if (from >= l->length) return 0;
    if (count > l->length - from) count = l->length - from;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t f = from + i, ahead = f >= l->pos ? f - l->pos : f + l->length - l->pos;
        for (uint32_t c = 0; c < ch; c++)       /* not yet wiped is silence */
            frames[(size_t)i * ch + c] = ahead < s->stale ? 0 : (float)s->data[(size_t)f * ch + c] / 32767;
    }
    return count;
}

/* The slot is silent: its new sound for its old. */
static void take(struct looper *l, struct slot *s)
{
    struct sound *n = s->next;
    s->next = 0;
    if (!l->length && !l->first) {
        l->length = n->length;
        l->pos = 0;
        for (int i = 0; i < SLOTS; i++) l->slot[i].stale = l->length;
    }
    if (l->length == n->length) {
        int16_t *old = s->data;
        s->data = n->data;
        n->data = old;
        s->filled = 1;
        s->version++;
        s->clearing = 0;
        s->stale = 0;
        s->over = 0;
    }
    finished(l, n);
}

/* The first recording is over: its length is the loop's. */
static void finish_first(struct looper *l)
{
    l->length = l->pos;
    l->pos = 0;
    l->first = 0;
    for (int i = 0; i < SLOTS; i++) {
        struct slot *s = &l->slot[i];
        if (s->record > 0) s->over = 0;         /* its end fades over its start */
        else s->stale = l->length;
    }
}

static void process(void *fx, float *frame, uint32_t count)
{
    struct looper *l = fx;
    const uint32_t ch = l->channels;

    for (; count; count--, frame += ch) {
        float in[2] = { frame[0], ch > 1 ? frame[1] : 0 }, out[2] = { 0, 0 };
        int busy = 0;

        for (int i = 0; i < SLOTS; i++) {
            struct slot *s = &l->slot[i];
            if (s->next && s->play <= 0 && s->record <= 0) take(l, s);
        }

        if (!l->length) {
            /* No loop yet: whoever records makes the first. It ends when
               one of its slots stops, or there is no more room. */
            int recording = 0, stopped = 0;
            for (int i = 0; i < SLOTS; i++) {
                struct slot *s = &l->slot[i];
                if (s->state == RECORDING && !l->first) s->record = 1;
                if (s->state == RECORDING && s->record > 0) recording = 1;
                if (s->state != RECORDING && s->record > 0) stopped = 1;
            }
            if (recording) l->first = 1;
            if (l->first && l->pos == l->max) {
                for (int i = 0; i < SLOTS; i++)
                    if (l->slot[i].state == RECORDING) l->slot[i].state = ACTIVE;
                stopped = 1;
            }
            if (l->first && stopped && l->pos >= l->min) finish_first(l);
        }

        if (l->first) {
            for (int i = 0; i < SLOTS; i++) {
                struct slot *s = &l->slot[i];
                if (!(s->record > 0)) continue;
                for (uint32_t c = 0; c < ch; c++) s->data[(size_t)l->pos * ch + c] = to16(in[c]);
                s->filled = 1;
                s->stale = 0;
            }
            l->pos++;
        } else if (l->length) {
            for (int i = 0; i < SLOTS; i++) {
                struct slot *s = &l->slot[i];
                int16_t *d = &s->data[(size_t)l->pos * ch];
                /* While recording over a loop, hear it only if it stays. */
                int state = s->clearing || s->next ? INACTIVE : s->state;
                int heard = state == ACTIVE || (state == RECORDING && l->overdub);
                if (s->stale) {
                    for (uint32_t c = 0; c < ch; c++) d[c] = 0;
                    s->stale--;
                    busy = 1;
                }
                s->play = toward(s->play, heard ? 1 : 0, l->fade);
                if (s->play > 0) {
                    for (uint32_t c = 0; c < ch; c++) out[c] += (float)d[c] / 32767 * s->play * s->volume;
                    busy = 1;
                }
                if (s->record <= 0) s->over = (float)l->overdub;
                else if (state == RECORDING) s->over = toward(s->over, (float)l->overdub, l->fade);
                s->record = toward(s->record, state == RECORDING ? 1 : 0, l->fade);
                if (s->record > 0) {
                    s->version++;
                    float keep = 1 - s->record * (1 - s->over);
                    for (uint32_t c = 0; c < ch; c++) d[c] = to16((float)d[c] / 32767 * keep + in[c] * s->record);
                    s->filled = 1;
                    busy = 1;
                }
                if (s->clearing && s->play <= 0 && s->record <= 0) {
                    clear(l, s);
                    busy = 1;
                    if (!l->length) break;
                }
                if (s->state != INACTIVE) busy = 1;
            }
            /* With nothing going on, wait at the start of the loop. */
            if (!busy || ++l->pos >= l->length) l->pos = 0;
        }

        for (uint32_t c = 0; c < ch; c++) frame[c] = in[c] * l->dry + out[c];
    }
}

/* Loops go on without anything coming in. */
static uint32_t tail(void *fx)
{
    const struct looper *l = fx;
    for (int i = 0; i < SLOTS; i++)
        if (l->slot[i].next || l->slot[i].play > 0 || l->slot[i].record > 0 || l->slot[i].state == RECORDING ||
            (l->slot[i].state == ACTIVE && l->slot[i].filled)) return SACL_FOREVER;
    return 0;
}

const struct sacl_effect *sacl_effect_entry(void)
{
    static const struct sacl_files files = { load, install, collect, unload, save };
    static const struct sacl_effect looper = {
        SACL_EFFECT_API, "looper", "Looper", params, P_COUNT,
        create, destroy, set, get, process, 0, tail, &files, 0, 0, 0,
    };
    return &looper;
}
