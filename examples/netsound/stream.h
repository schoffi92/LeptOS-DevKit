#pragma once
/*
 * stream.h - the receiver's stock of sound: packets go in as they come, in
 * lumps, late, twice or not at all; sound comes out evenly, at our card's
 * rate and speed.
 *
 * Two threads may use it at once: one puts, one reads.
 */
#include <stdint.h>

#include "clock.h"
#include "filter.h"
#include "rtp.h"

#define STREAM_RING 32768u              /* frames: 0.68 s at 48000 Hz */

struct stream_stats {
    double   waiting;                   /* s of sound, the last second's mean */
    double   speed;                     /* what clock_speed() said */
    uint64_t lost;                      /* frames that never came, or too late */
    uint32_t dropouts;                  /* times it ran out of sound */
    uint32_t jumps;                     /* times too much waited, and was skipped */
};

struct stream {
    float    ring[2][STREAM_RING];
    double   delay;                     /* s of sound that should wait */
    /* The putter's; the reader looks at newest, start, rate, streams. */
    int64_t  newest;                    /* one past the last frame there */
    int64_t  start;                     /* the stream's first */
    uint32_t rate;
    uint32_t streams;                   /* how many have begun */
    uint32_t stamp;                     /* RTP's number of `newest` */
    uint32_t source;
    /* The reader's; the putter looks at `at`. */
    int64_t  at;                        /* the oldest frame still needed */
    double   part;                      /* the position is at + part */
    uint32_t playing;                   /* the number of the stream that plays, or 0 */
    uint32_t to_rate;
    int      filling;                   /* it ran out: wait until there is enough again */
    float    gain, last[2];
    double   sum;
    uint32_t reads, frames;             /* since the last clock_speed() */
    struct clock  clock;
    struct filter filter;
    struct stream_stats stats;
};

/* delay: seconds of sound to keep waiting (0.01 to 0.3). */
void stream_init(struct stream *s, double delay);

void stream_put(struct stream *s, const struct rtp *r);

/* The next frames for a card of this rate; silence if there are none. */
void stream_read(struct stream *s, float *left, float *right, uint32_t frames, uint32_t rate);
