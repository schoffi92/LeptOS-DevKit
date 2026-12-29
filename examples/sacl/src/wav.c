/* SPDX-License-Identifier: LGPL-2.1-only
 * wav.c - see wav.h. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wav.h"

#define TAPS 24                 /* each side of the sample wanted */

static uint32_t u16(const unsigned char *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t u32(const unsigned char *p) { return u16(p) | u16(p + 2) << 16; }

static float sample(const unsigned char *p, uint32_t bits, int is_float)
{
    if (is_float) {
        uint32_t v = u32(p);
        float f;
        if ((v & 0x7f800000) == 0x7f800000) return 0;           /* not a number */
        memcpy(&f, &v, 4);
        return f > 8 ? 8 : f < -8 ? -8 : f;
    }
    switch (bits) {
    case 8:  return ((float)p[0] - 128) / 128;
    case 16: return (float)(int16_t)u16(p) / 32767;             /* as SACL's own */
    case 24: return (float)((int32_t)(u16(p) << 8 | (uint32_t)p[2] << 24) >> 8) / 8388608;
    default: return (float)((double)(int32_t)u32(p) / 2147483648.0);
    }
}

/* Windowed sinc: slow and good, as nobody waits for it. */
static float at(const float *x, uint32_t count, uint32_t channels, uint32_t c, double t, double cut)
{
    double sum = 0, weight = 0, reach = TAPS / cut;
    int64_t from = (int64_t)ceil(t - reach), to = (int64_t)floor(t + reach);
    for (int64_t i = from; i <= to; i++) {
        double d = t - (double)i, a = M_PI * d * cut;
        double w = (a == 0 ? 1 : sin(a) / a) * (0.5 + 0.5 * cos(M_PI * d / reach));
        weight += w;
        if (i >= 0 && i < count) sum += w * x[(uint64_t)i * channels + c];
    }
    return (float)(sum / weight);
}

const char *wav_read(const char *path, uint32_t rate, uint32_t channels, uint32_t most, struct wav *out)
{
    unsigned char h[40], *raw = 0;
    float *x = 0;
    const char *why = 0;
    memset(out, 0, sizeof *out);
    FILE *f = fopen(path, "rb");
    if (!f) return "cannot open it";
    if (fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) { fclose(f); return "not a WAV file"; }

    uint32_t kind = 0, ch = 0, from = 0, bits = 0, size;
    for (;;) {
        if (fread(h, 1, 8, f) != 8) { fclose(f); return "no sound in it"; }
        size = u32(h + 4);
        if (!memcmp(h, "data", 4)) break;
        uint64_t skip = (uint64_t)size + (size & 1);
        if (!memcmp(h, "fmt ", 4) && size >= 16) {
            uint32_t n = size < sizeof h ? size : sizeof h;
            if (fread(h, 1, n, f) != n) { fclose(f); return "it is cut short"; }
            skip -= n;
            kind = u16(h); ch = u16(h + 2); from = u32(h + 4); bits = u16(h + 14);
            if (kind == 0xfffe && n >= 26) kind = u16(h + 24);  /* extensible */
        }
        if (skip > 0x7fffffff || fseek(f, (long)skip, SEEK_CUR)) { fclose(f); return "it is cut short"; }
    }
    int is_float = kind == 3 && bits == 32;
    if (!is_float && !(kind == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32))) { fclose(f); return "not PCM or 32-bit float"; }
    if (ch < 1 || ch > 2 || from < 4000 || from > 192000) { fclose(f); return "not mono or stereo, 4 to 192 kHz"; }

    out->rate = rate = rate ? rate : from;
    out->channels = channels = channels ? channels : ch;

    /* What is in the file, not what it says: only as much as is wanted. */
    uint32_t frame = ch * bits / 8, count = 0, has = size / frame;
    double ratio = (double)from / rate;
    uint64_t need = (uint64_t)(most * ratio) + TAPS * 50;
    uint32_t want = has < need ? has : (uint32_t)need;
    x = malloc((size_t)(want ? want : 1) * ch * sizeof *x);
    raw = malloc((size_t)frame * 4096);
    if (!x || !raw) { why = "not enough memory"; goto end; }
    while (count < want) {
        size_t n = fread(raw, frame, want - count < 4096 ? want - count : 4096, f);
        if (!n) break;
        for (size_t i = 0; i < n * ch; i++) x[(size_t)count * ch + i] = sample(raw + i * (bits / 8), bits, is_float);
        count += (uint32_t)n;
    }
    if (!count) { why = "no sound in it"; goto end; }

    uint64_t total = (uint64_t)(count / ratio + 0.5);
    if (!total) total = 1;
    out->cut = total > most || (count == want && has > want);
    if (total > most) total = most;
    out->frames = malloc((size_t)total * channels * sizeof(float));
    if (!out->frames) { why = "not enough memory"; goto end; }
    out->count = (uint32_t)total;
    double cut = ratio > 1 ? 1 / ratio : 1;
    for (uint64_t i = 0; i < total; i++) {
        float v[2] = { 0, 0 };
        for (uint32_t c = 0; c < ch; c++) v[c] = from == rate ? x[i * ch + c] : at(x, count, ch, c, (double)i * ratio, cut);
        if (ch == 1) v[1] = v[0];
        if (channels == 1) out->frames[i] = ch == 1 ? v[0] : (v[0] + v[1]) / 2;
        else out->frames[2 * i] = v[0], out->frames[2 * i + 1] = v[1];
    }
end:
    free(x);
    free(raw);
    fclose(f);
    return why;
}

/* ---- Writing ---------------------------------------------------------- */

static void w32(unsigned char *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (unsigned char)(v >> 8 * i); }

const char *wav_begin(struct wav_out *w, const char *path, uint32_t rate, uint32_t channels)
{
    unsigned char h[44] = { 0 };
    size_t n = strlen(path);
    memset(w, 0, sizeof *w);
    w->rate = rate;
    w->channels = channels;
    if (!(w->path = malloc(n + 6))) return "not enough memory";
    memcpy(w->path, path, n);
    memcpy(w->path + n, ".part", 6);
    if (!(w->file = fopen(w->path, "wb"))) { free(w->path); w->path = 0; return "cannot write it"; }
    if (fwrite(h, 1, sizeof h, w->file) != sizeof h) { wav_end(w, 0); return "cannot write it"; }
    return 0;
}

const char *wav_more(struct wav_out *w, const float *frames, uint32_t count)
{
    unsigned char b[1024];
    for (uint64_t i = 0, all = (uint64_t)count * w->channels; i < all;) {
        size_t n = 0;
        for (; n < sizeof b && i < all; i++, n += 2) {
            float v = frames[i] * 32767;
            int32_t s = v > 32767 ? 32767 : v < -32768 ? -32768 : (int32_t)(v < 0 ? v - 0.5f : v + 0.5f);
            b[n] = (unsigned char)s;
            b[n + 1] = (unsigned char)(s >> 8);
        }
        if (fwrite(b, 1, n, w->file) != n) return "cannot write it: is the disk full?";
    }
    w->count += count;
    return 0;
}

static int head(struct wav_out *w)
{
    unsigned char h[44];
    uint32_t frame = 2 * w->channels, size = w->count * frame;
    memcpy(h, "RIFF", 4); w32(h + 4, 36 + size); memcpy(h + 8, "WAVEfmt ", 8); w32(h + 16, 16);
    w32(h + 20, 1 | w->channels << 16); w32(h + 24, w->rate); w32(h + 28, w->rate * frame);
    w32(h + 32, frame | 16u << 16); memcpy(h + 36, "data", 4); w32(h + 40, size);
    return !fseek(w->file, 0, SEEK_SET) && fwrite(h, 1, sizeof h, w->file) == sizeof h;
}

const char *wav_sync(struct wav_out *w)
{
    return head(w) && !fseek(w->file, 0, SEEK_END) && !fflush(w->file) ? 0 : "cannot write it: is the disk full?";
}

const char *wav_end(struct wav_out *w, int keep)
{
    const char *why = 0;
    if (!w->file) return "cannot write it";
    if (keep && !head(w)) why = "cannot write it";
    if (fclose(w->file) && keep) why = "cannot write it: is the disk full?";
    if (keep && !why) {
        size_t n = strlen(w->path) - 5;
        char *path = malloc(n + 1);
        if (path) {
            memcpy(path, w->path, n);
            path[n] = 0;
            if (rename(w->path, path)) why = "cannot give it its name";
            free(path);
        } else {
            why = "not enough memory";
        }
    }
    if (!keep || why) remove(w->path);
    free(w->path);
    memset(w, 0, sizeof *w);
    return why;
}
