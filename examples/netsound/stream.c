/*
 * stream.c - the receiver's stock of sound (stream.h).
 *
 * Frames are numbered from the program's start on and sit in the ring at
 * number % STREAM_RING. The putter writes the samples first and `newest`
 * after them, so the reader never sees a number without its sound.
 */
#include <string.h>

#include "shared.h"
#include "stream.h"

#define MASK (STREAM_RING - 1)

void stream_init(struct stream *s, double delay)
{
    memset(s, 0, sizeof *s);
    s->delay = delay;
    s->newest = s->at = STREAM_RING;
    s->stats.speed = 1;
}

/* ---- Putting --------------------------------------------------------------- */

static void begin(struct stream *s, const struct rtp *r)
{
    s->source = r->source;
    s->stamp = r->stamp;
    for (int c = 0; c < 2; c++)         /* the filter looks back a little */
        for (int64_t i = s->newest - FILTER_TAPS; i < s->newest; i++)
            s->ring[c][i & MASK] = 0;
    STORE(s->start, s->newest);
    STORE(s->rate, r->rate);
    STORE(s->streams, s->streams + 1);
}

void stream_put(struct stream *s, const struct rtp *r)
{
    if (r->frames > STREAM_RING / 8)
        return;
    int32_t ahead = (int32_t)(r->stamp - s->stamp);
    if (!s->streams || r->source != s->source || r->rate != s->rate ||
        ahead > (int32_t)STREAM_RING / 4 || ahead < -(int32_t)STREAM_RING / 4) {
        begin(s, r);
        ahead = 0;
    }
    int64_t first = s->newest + ahead, end = first + r->frames;
    if (ahead < 0) {                    /* late, or a second copy */
        if (first < s->start || first <= LOAD(s->at) + FILTER_TAPS)
            return;                     /* its time is over */
    }
    for (int64_t i = s->newest; i < first; i++)     /* a gap: silent, unless it comes */
        s->ring[0][i & MASK] = s->ring[1][i & MASK] = 0;
    if (ahead > 0)
        s->stats.lost += (uint32_t)ahead;
    else if (ahead < 0)
        s->stats.lost -= s->stats.lost < r->frames ? s->stats.lost : r->frames;
    const uint8_t *p = r->samples;
    for (int64_t i = first; i < end; i++, p += 4) {
        s->ring[0][i & MASK] = (int16_t)(p[0] << 8 | p[1]) / 32768.0f;
        s->ring[1][i & MASK] = (int16_t)(p[2] << 8 | p[3]) / 32768.0f;
    }
    if (end > s->newest) {
        s->stamp += (uint32_t)(end - s->newest);
        STORE(s->newest, end);
    }
}

/* ---- Reading --------------------------------------------------------------- */

static void go_to(struct stream *s, int64_t at)
{
    STORE(s->at, at);
    s->part = 0;
    s->sum = 0;
    s->reads = s->frames = 0;
    s->gain = 0;                        /* no click: it fades in */
}

/* Nothing to play: what was last heard dies away instead of breaking off. */
static void silence(struct stream *s, float *left, float *right, uint32_t frames)
{
    for (uint32_t i = 0; i < frames; i++) {
        left[i] = s->last[0] *= 0.98f;
        right[i] = s->last[1] *= 0.98f;
    }
}

void stream_read(struct stream *s, float *left, float *right, uint32_t frames, uint32_t rate)
{
    uint32_t stream = LOAD(s->streams), from = LOAD(s->rate);
    int64_t newest = LOAD(s->newest);
    if (!stream || !rate) {
        silence(s, left, right, frames);
        return;
    }
    int64_t want = (int64_t)(s->delay * from);
    if (s->playing != stream || s->to_rate != rate) {
        if (newest - LOAD(s->start) < want + FILTER_TAPS) {
            s->playing = 0;             /* wait until there is enough */
            silence(s, left, right, frames);
            return;
        }
        filter_init(&s->filter, from, rate);
        clock_reset(&s->clock);
        s->stats.speed = 1;
        s->playing = stream;
        s->to_rate = rate;
        s->filling = 0;
        go_to(s, newest - want);
    }
    if (s->filling) {                   /* what is known of the clock stays */
        if (newest - s->at < want + FILTER_HALF) {
            silence(s, left, right, frames);
            return;
        }
        s->filling = 0;
        go_to(s, newest - want);
    }

    double waiting = (double)(newest - s->at) - s->part;
    if (waiting > (double)want + from / 4) {        /* a stall, then all at once */
        s->stats.jumps++;
        go_to(s, newest - want);
        waiting = (double)want;
    }
    s->sum += waiting;
    s->reads++;
    s->frames += frames;
    if (s->frames >= rate) {
        s->stats.waiting = s->sum / s->reads / from;
        s->stats.speed = clock_speed(&s->clock, s->stats.waiting - s->delay);
        s->sum = 0;
        s->reads = s->frames = 0;
    }

    double step = s->stats.speed * from / rate, part = s->part;
    int64_t at = s->at;
    for (uint32_t i = 0; i < frames; i++) {
        if (at + FILTER_HALF >= newest) {
            s->stats.dropouts++;
            silence(s, left + i, right + i, frames - i);
            s->filling = 1;
            STORE(s->at, at);
            return;
        }
        left[i] = s->last[0] = s->gain * filter_at(&s->filter, s->ring[0], MASK, at, (float)part);
        right[i] = s->last[1] = s->gain * filter_at(&s->filter, s->ring[1], MASK, at, (float)part);
        if (s->gain < 1)
            s->gain = s->gain + 0.005f < 1 ? s->gain + 0.005f : 1;
        part += step;
        int64_t whole = (int64_t)part;
        at += whole;
        part -= (double)whole;
    }
    s->part = part;
    STORE(s->at, at);
}
