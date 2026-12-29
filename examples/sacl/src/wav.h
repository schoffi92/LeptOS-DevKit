/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * wav.h - a WAV file's sound, at the rate and channels an effect wants.
 */
#ifndef SACL_WAV_H
#define SACL_WAV_H

#include <stdint.h>

struct wav {
    float *frames;              /* free() it */
    uint32_t count;             /* frames */
    int cut;                    /* the file has more than `most` frames */
    uint32_t rate, channels;
};

/* PCM of 8, 16, 24 or 32 bits, or 32-bit float; 1 or 2 channels; 4 to 192
   kHz. `most`: frames wanted, at `rate`. `rate` or `channels` 0:
   the file's own. Returns 0, or why not. */
const char *wav_read(const char *path, uint32_t rate, uint32_t channels, uint32_t most, struct wav *out);

/* Write 16-bit WAV files. The file is NAME.part until wav_end(w, 1): a file
   of that name stays as it was if anything goes wrong. wav_end(w, 0) gives
   up. All give 0, or why not. */
struct wav_out { void *file; char *path; uint32_t rate, channels, count; };
const char *wav_begin(struct wav_out *w, const char *path, uint32_t rate, uint32_t channels);
const char *wav_more(struct wav_out *w, const float *frames, uint32_t count);
/* So far it can be read, whatever happens next. */
const char *wav_sync(struct wav_out *w);
const char *wav_end(struct wav_out *w, int keep);

#endif
