/* SPDX-License-Identifier: LGPL-2.1-only
 * record.c - see record.h. */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "record.h"

#define PIECE        256
#define SYNC_SECONDS 5          /* a crash costs no more than these */

void sacl_record_init(struct sacl_record *r, uint32_t rate, uint32_t channels)
{
    memset(r, 0, sizeof *r);
    r->rate = rate;
    r->channels = channels;
    r->most = 2000000000u / (2 * channels);     /* a WAV file ends at 4 GB, many programs at 2 */
}

static int there(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f) fclose(f);
    return f != 0;
}

static const char *begin(struct sacl_record *r, const char *path)
{
    char part[SACL_RECORD_PATH + 8];
    size_t n = strlen(path), stem = n;
    const char *end = ".wav", *why;
    if (n > 4 && !strcasecmp(path + n - 4, ".wav")) { stem = n - 4; end = path + stem; }
    if (!n || stem + 12 > sizeof r->path) return "its name is too long";
    for (int i = 1; i < 10000; i++) {
        if (i == 1) snprintf(r->path, sizeof r->path, "%.*s%s", (int)stem, path, end);
        else snprintf(r->path, sizeof r->path, "%.*s-%d%s", (int)stem, path, i, end);
        snprintf(part, sizeof part, "%s.part", r->path);
        if (there(r->path) || there(part)) continue;
        if ((why = wav_begin(&r->wav, r->path, r->rate, r->channels))) return why;
        if (path != r->want) strcpy(r->want, path);
        r->synced = 0;
        r->fault = SACL_FINE;
        r->open = 1;
        return 0;
    }
    return "too many of that name";
}

const char *sacl_record_end(struct sacl_record *r)
{
    if (!r->open) return 0;
    r->open = 0;
    return wav_end(&r->wav, 1);
}

const char *sacl_record_put(struct sacl_record *r, const char *path, const float *frames, uint32_t count)
{
    const char *why;
    if (r->open && strcmp(path, r->want) && (why = sacl_record_end(r))) return why;
    if (!r->open && (why = begin(r, path))) return why;
    while (count) {
        float x[PIECE * 2];
        uint32_t k = count < PIECE ? count : PIECE;
        if (r->wav.count >= r->most) {
            if ((why = sacl_record_end(r)) || (why = begin(r, r->want))) return why;
        }
        if (k > r->most - r->wav.count) k = r->most - r->wav.count;
        memcpy(x, frames, (size_t)k * r->channels * sizeof(float));
        sacl_guard(&r->fault, x, k * r->channels);
        why = wav_more(&r->wav, x, k);
        if (!why && r->wav.count - r->synced >= r->rate * SYNC_SECONDS) {
            why = wav_sync(&r->wav);
            r->synced = r->wav.count;
        }
        if (why) { sacl_record_end(r); return why; }
        frames += (size_t)k * r->channels;
        count -= k;
    }
    return 0;
}
