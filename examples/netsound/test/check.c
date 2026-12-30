/*
 * check.c - tests netsound's parts on the build machine (make check): the
 * packets, the filter, and the receiver's stock with a sender whose clock is
 * another, whose packets come unevenly and get lost.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../stream.h"

#define AUDIO_FRAMES 256             /* a block of the audio graph */
#define PI 3.14159265358979323846

static int good, bad;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    ok ? good++ : bad++;
}

static uint32_t seed = 1;
static double rnd(void)                 /* 0 to 1 */
{
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) / 16777216.0;
}

static void packets(void)
{
    uint8_t p[RTP_HEADER + 8 + 16] = { 0 };
    struct rtp r;
    rtp_header(p, 0xFFFE, 0xFFFFFF00u, 0xDEADBEEFu);
    rtp_frame(p + 12, 0.5f, -1.5f);
    rtp_frame(p + 16, NAN, 1.0f);
    int ok = rtp_parse(p, 20, &r) == 0 && r.sequence == 0xFFFE && r.stamp == 0xFFFFFF00u &&
             r.source == 0xDEADBEEFu && r.frames == 2 && r.rate == 48000 && r.samples == p + 12;
    ok &= p[12] == 0x40 && p[13] == 0x00 && p[14] == 0x80 && p[15] == 0x01;     /* clipped */
    ok &= p[16] == 0 && p[17] == 0 && p[18] == 0x7F && p[19] == 0xFF;
    check(ok, "a packet, written and read");
    p[1] = 10;
    check(rtp_parse(p, 20, &r) == 0 && r.rate == 44100, "payload type 10 is 44100 Hz");
    p[1] = 0;
    check(rtp_parse(p, 20, &r) < 0, "another payload type is refused");
    p[1] = 96;
    p[0] = 0x80 | 0x10 | 1;             /* a contributor, and an extension of 1 word */
    p[18] = 0; p[19] = 1;
    check(rtp_parse(p, 28, &r) == 0 && r.samples == p + 24 && r.frames == 1, "header extensions");
    int in = 1;
    for (int i = 0; i < 2000000; i++) { /* anything: never outside the packet */
        uint8_t q[64];
        size_t n = (size_t)(rnd() * 65);
        for (size_t k = 0; k < n; k++)
            q[k] = (uint8_t)(rnd() * 256);
        if (n)
            q[0] = (uint8_t)(0x80 | (q[0] & 0x3F));
        if (rtp_parse(q, n, &r) == 0)
            in &= r.frames > 0 && r.samples >= q && r.samples + 4 * r.frames <= q + n;
    }
    check(in, "2 million damaged packets");
}

/* How far a sine read at another rate is from the true one, in dB. */
static double filter_error(double from, double to, double hz)
{
    static struct filter f;
    static float ring[4096];
    filter_init(&f, from, to);
    for (int i = 0; i < 4096; i++)
        ring[i] = (float)sin(2 * PI * hz * i / from);
    double wrong = 0, all = 0, pos = 100;
    for (int i = 0; i < 3000 && pos < 4000; i++, pos += from / to) {
        double want = sin(2 * PI * hz * pos / from);
        double got = filter_at(&f, ring, 4095, (int64_t)pos, (float)(pos - floor(pos)));
        wrong += (got - want) * (got - want);
        all += want * want;
    }
    return 10 * log10(wrong / all);
}

/* The receiver against a sender with another clock. */
struct run {
    double ppm, jitter, loss;           /* s, and the part of the packets */
    double seconds;
    uint32_t rate;                      /* our card's */
};
struct result {
    double least, most;                 /* s that waited, after the first minute */
    double speed, wobble;               /* the mean of the last minute, and its range */
    double noise;                       /* dB: what is not the tone */
    struct stream_stats stats;
};

static struct result simulate(struct run k)
{
    static struct stream s;
    struct result r = { .least = 1 };
    uint8_t p[RTP_HEADER + RTP_FRAMES * 4];
    stream_init(&s, 0.06);
    double sender = 48000 * (1 + k.ppm / 1e6), hz = 1000;
    uint32_t stamp = 0xFFFF0000u;       /* it wraps on the way */
    uint64_t frame = 0;
    double due = 0, arrives = 0, low = 1, high = 0, sum = 0;
    int n = 0;
    /* The tone that fits a short piece at the end best (least squares). */
    double ss = 0, cc = 0, all = 0, s2 = 0, c2 = 0, sc = 0;
    double phase = 0;
    for (uint64_t block = 0; ; block++) {
        double t = block * (double)AUDIO_FRAMES / k.rate;
        if (t >= k.seconds)
            break;
        while (arrives <= t) {
            rtp_header(p, 0, stamp, 7);
            for (int i = 0; i < RTP_FRAMES; i++) {
                float v = (float)(0.5 * sin(2 * PI * fmod(hz * (double)(frame + i) / 48000, 1)));
                rtp_frame(p + RTP_HEADER + 4 * i, v, v);
            }
            struct rtp q;
            rtp_parse(p, sizeof p, &q);
            if (rnd() >= k.loss)
                stream_put(&s, &q);
            stamp += RTP_FRAMES;
            frame += RTP_FRAMES;
            due = (double)(frame + RTP_FRAMES) / sender;
            double when = due + rnd() * k.jitter;
            arrives = when > arrives ? when : arrives;
        }
        float left[AUDIO_FRAMES], right[AUDIO_FRAMES];
        stream_read(&s, left, right, AUDIO_FRAMES, k.rate);
        if (t > 60) {
            if (s.stats.waiting < r.least) r.least = s.stats.waiting;
            if (s.stats.waiting > r.most) r.most = s.stats.waiting;
        }
        if (t > k.seconds - 60) {
            if (s.stats.speed < low) low = s.stats.speed;
            if (s.stats.speed > high) high = s.stats.speed;
            sum += s.stats.speed;
            n++;
        }
        if (t > k.seconds - 0.4) {
            for (int i = 0; i < AUDIO_FRAMES; i++) {
                double sn = sin(phase), cs = cos(phase);
                ss += left[i] * sn;
                cc += left[i] * cs;
                s2 += sn * sn;
                c2 += cs * cs;
                sc += sn * cs;
                all += left[i] * left[i];
                phase += 2 * PI * hz * s.stats.speed / k.rate;
            }
        }
    }
    r.speed = (sum / n - 1) * 1e6;
    r.wobble = (high - low) * 1e6;
    double tone = (ss * ss * c2 - 2 * ss * cc * sc + cc * cc * s2) / (s2 * c2 - sc * sc);
    r.noise = 10 * log10(fabs(all - tone) / all + 1e-12);
    r.stats = s.stats;
    return r;
}

static void show(const char *name, struct result r)
{
    printf("     %s: %.1f to %.1f ms wait, speed %+.1f ppm (wobble %.1f), noise %.0f dB, "
           "%u dropouts, %u jumps, %llu lost\n", name, r.least * 1000, r.most * 1000, r.speed,
           r.wobble, r.noise, (unsigned)r.stats.dropouts, (unsigned)r.stats.jumps,
           (unsigned long long)r.stats.lost);
}

int main(void)
{
    packets();

    double same = filter_error(48000, 48000 * 1.0001, 10000);
    double down = filter_error(48000, 44100, 10000), up = filter_error(44100, 48000, 10000);
    printf("     filter: %.0f, %.0f, %.0f dB\n", same, down, up);
    check(same < -70 && down < -70 && up < -70, "the filter: 10 kHz at another speed and rate");

    /* --- The clock ------------------------------------------------------- */
    struct result r = simulate((struct run){ 0, 0.004, 0, 120, 48000 });
    show("same clocks", r);
    check(r.stats.dropouts == 0 && r.stats.jumps == 0 && r.noise < -60, "same clocks: clean sound");

    static const double ppms[] = { 200, -200, 20 };
    for (int i = 0; i < 3; i++) {
        char what[80];
        r = simulate((struct run){ ppms[i], 0.004, 0, 600, 48000 });
        snprintf(what, sizeof what, "%+.0f ppm", ppms[i]);
        show(what, r);
        snprintf(what, sizeof what, "a sender %+.0f ppm off: the speed follows it", ppms[i]);
        check(fabs(r.speed - ppms[i]) < 5, what);
        snprintf(what, sizeof what, "... 60 ms wait, and it stays so");
        check(r.least > 0.055 && r.most < 0.065 && !r.stats.dropouts && !r.stats.jumps, what);
        snprintf(what, sizeof what, "... evenly: the pitch moves by less than a cent");
        check(r.wobble > 0 && r.wobble < 578 && r.noise < -50, what);
    }
    r = simulate((struct run){ 150, 0.02, 0.01, 300, 44100 });
    show("bad network", r);
    check(fabs(r.speed - 150) < 40 && !r.stats.dropouts && !r.stats.jumps && r.stats.lost > 0,
          "1 % lost, 20 ms uneven, a card of 44100 Hz");

    struct clock c;
    clock_reset(&c);
    double least = 2, most = 0;
    for (int i = 0; i < 3600; i++) {    /* far too much waits, for an hour */
        double v = clock_speed(&c, 0.2);
        if (v < least) least = v;
        if (v > most) most = v;
    }
    check(most <= 1 + CLOCK_MOST + 1e-12 && most > 1 + CLOCK_MOST / 2 && least >= 1 - CLOCK_MOST - 1e-12,
          "never more than 0.1 % faster");
    int seconds = 0;
    while (seconds < 3600 && clock_speed(&c, -0.01) >= 1)
        seconds++;
    printf("     back after %d s\n", seconds);
    check(seconds < 60, "... and soon back after a long disturbance");

    /* --- What a network does --------------------------------------------- */
    static struct stream s;
    uint8_t p[RTP_HEADER + RTP_FRAMES * 4] = { 0 };
    float a[AUDIO_FRAMES], b[AUDIO_FRAMES];
    struct rtp q;
    stream_init(&s, 0.02);
    for (int i = 0; i < 20; i++) {      /* two swapped, one twice */
        int k = i == 10 ? 11 : i == 11 ? 10 : i;
        rtp_header(p, 0, (uint32_t)k * RTP_FRAMES, 1);
        rtp_parse(p, sizeof p, &q);
        stream_put(&s, &q);
        if (i == 5)
            stream_put(&s, &q);
    }
    check(s.stats.lost == 0 && s.newest - s.start == 20 * RTP_FRAMES, "packets out of order and twice");
    for (int i = 0; i < 100; i++)
        stream_read(&s, a, b, AUDIO_FRAMES, 48000);
    check(s.stats.dropouts >= 1, "a sender that stops: silence");
    uint32_t before = s.stats.dropouts;
    for (int i = 0; i < 400; i++) {     /* another one, all other numbers */
        rtp_header(p, 0, 123456789u + (uint32_t)i * RTP_FRAMES, 2);
        for (int f = 0; f < RTP_FRAMES; f++)
            rtp_frame(p + RTP_HEADER + 4 * f, 0.25f, 0.25f);
        rtp_parse(p, sizeof p, &q);
        stream_put(&s, &q);
        if (i % 16 != 15)               /* 240 in and 256 out: 15 of 16 */
            stream_read(&s, a, b, AUDIO_FRAMES, 48000);
    }
    check(fabsf(a[100] - 0.25f) < 0.001f && s.stats.dropouts == before, "another stream: it plays");
    for (int i = 0; i < 60; i++) {      /* 0.3 s at once */
        rtp_header(p, 0, 123456789u + (uint32_t)(400 + i) * RTP_FRAMES, 2);
        rtp_parse(p, sizeof p, &q);
        stream_put(&s, &q);
    }
    stream_read(&s, a, b, AUDIO_FRAMES, 48000);
    check(s.stats.jumps == 1 && s.newest - s.at < 48000 / 20, "much at once: skipped, no growing delay");
    a[0] = 1;
    s.stats.dropouts = 0;
    for (int i = 0; i < 100; i++)
        stream_read(&s, a, b, AUDIO_FRAMES, 48000);
    printf("     dropouts after the end: %u\n", (unsigned)s.stats.dropouts);
    check(s.stats.dropouts == 1, "one end is one dropout, not one a block");

    printf("%d checks passed, %d failed\n", good, bad);
    return bad != 0;
}
