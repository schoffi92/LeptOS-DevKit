/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * out.h - a named channel of audiod's, for what an effect sends (struct
 * sacl_send). The volume mixer shows it by its name.
 */
#ifndef SACL_OUT_H
#define SACL_OUT_H

#include <stdint.h>
#include <audio.h>
#include "guard.h"
#include "protect.h"

struct sacl_out {
    uint32_t rate, channels;
    char name[AUDIO_NAME_MAX];
    int open;
    struct audio_stream stream;
    enum sacl_fault fault;
    uint32_t again;             /* frames until audiod is asked again */
    uint64_t lost;              /* frames nobody hears */
    struct sacl_protect *protect;       /* 0, or the caller's: what it is sent goes through it */
};

void sacl_out_init(struct sacl_out *o, uint32_t rate, uint32_t channels);

/* Send `count` frames under `name`: the channel opens with the first, and
   another name makes another channel. wait 0: what does not fit now is
   lost, for one who must not wait. */
void sacl_out_put(struct sacl_out *o, const char *name, const float *frames, uint32_t count, int wait);

/* Let what was sent be heard, up to ms, and close it. */
void sacl_out_close(struct sacl_out *o, uint32_t ms);

#endif
