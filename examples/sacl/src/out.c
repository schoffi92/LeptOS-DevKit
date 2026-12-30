/* SPDX-License-Identifier: LGPL-2.1-only
 * out.c - see out.h. */
#include <string.h>
#include "out.h"

#define PIECE 256

void sacl_out_init(struct sacl_out *o, uint32_t rate, uint32_t channels)
{
    memset(o, 0, sizeof *o);
    o->rate = rate;
    o->channels = channels;
}

void sacl_out_close(struct sacl_out *o, uint32_t ms)
{
    if (o->open) {
        if (ms) audio_drain(&o->stream, ms);
        audio_close(&o->stream);
    }
    o->open = 0;
    o->again = 0;
}

void sacl_out_put(struct sacl_out *o, const char *name, const float *frames, uint32_t count, int wait)
{
    char want[AUDIO_NAME_MAX];
    size_t n = strlen(name);
    if (n > sizeof want - 1) n = sizeof want - 1;
    memcpy(want, name, n);
    want[n] = 0;
    if (strcmp(want, o->name)) {
        sacl_out_close(o, 0);
        strcpy(o->name, want);
    }
    if (!o->open) {
        if (o->again > count) { o->again -= count; o->lost += count; return; }
        o->open = audio_open(&o->stream, o->rate, o->channels, o->name) == 0;
        o->again = o->rate;             /* no audiod, or full: in a second */
        if (!o->open) { o->lost += count; return; }
    }
    while (count) {
        float x[PIECE * 2];
        int16_t pcm[PIECE * 2];
        uint32_t k = count < PIECE ? count : PIECE, fits = wait ? k : audio_space(&o->stream);
        memcpy(x, frames, (size_t)k * o->channels * sizeof(float));
        sacl_guard(&o->fault, x, k * o->channels);
        if (o->protect) sacl_protect_process(o->protect, x, k);
        for (uint32_t i = 0; i < k * o->channels; i++) {
            float v = x[i] * 32767;
            pcm[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v < 0 ? v - 0.5f : v + 0.5f);
        }
        if (fits > k) fits = k;
        if (fits && audio_write(&o->stream, pcm, fits) != (int64_t)fits) {
            o->lost += count;           /* audiod went away */
            sacl_out_close(o, 0);
            o->again = o->rate;
            return;
        }
        o->lost += k - fits;
        frames += (size_t)k * o->channels;
        count -= k;
    }
}
