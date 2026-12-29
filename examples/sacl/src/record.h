/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * record.h - WAV files of what an effect sends (struct sacl_send). Never
 * over another file: if NAME.wav is there it becomes NAME-2.wav.
 */
#ifndef SACL_RECORD_H
#define SACL_RECORD_H

#include <stdint.h>
#include "guard.h"
#include "wav.h"

#define SACL_RECORD_PATH 320

struct sacl_record {
    uint32_t rate, channels, most;      /* most: frames in one file */
    int open;
    char want[SACL_RECORD_PATH];        /* what was asked for */
    char path[SACL_RECORD_PATH];        /* what it became */
    struct wav_out wav;
    uint32_t synced;
    enum sacl_fault fault;
};

void sacl_record_init(struct sacl_record *r, uint32_t rate, uint32_t channels);

/* Add frames to the file for `path`: the first begins it, and another path
   ends it and begins another. This can wait for the disk. 0, or why not:
   then what could be written is kept, and no file is open. */
const char *sacl_record_put(struct sacl_record *r, const char *path, const float *frames, uint32_t count);

/* The file is complete. */
const char *sacl_record_end(struct sacl_record *r);

#endif
