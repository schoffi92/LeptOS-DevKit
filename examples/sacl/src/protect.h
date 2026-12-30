/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * protect.h - the last thing before the speakers: the volume, and what keeps
 * sound from harming them, whatever the pedals do.
 *
 *  - a low cut takes away what only moves the cones: rumble, and a constant
 *    offset, which heats a coil that stands still;
 *  - sound that stays loud is turned down slowly, to an average that the
 *    speakers can take for long. Short peaks do not count much;
 *  - no sample is louder than the highest level. The gain is down before the
 *    peak comes, so a loud tone stays a tone.
 *
 * It cannot know the speakers, nor how far the amplifier is turned up.
 */
#ifndef SACL_PROTECT_H
#define SACL_PROTECT_H

#include <stdint.h>

struct sacl_output {
    float volume;       /* dB, -60 to 0; -60: silence */
    int protect;        /* 0: none of what follows */
    float highest;      /* dB, -24 to 0 */
    float average;      /* dB, -30 to 0 (a full square wave has 0, a sine -3); 0: no limit */
    float low_cut;      /* Hz, 10 to 300, 12 dB an octave; 0: none */
};

#define SACL_OUTPUT_FIRST { 0, 1, -1, -6, 20 }

/* Brings each into its range; what is no number becomes as at first. */
void sacl_output_mend(struct sacl_output *);

struct sacl_protect;
/* 0: no memory, or a rate or number of channels (1 or 2) it does not take. */
struct sacl_protect *sacl_protect_new(uint32_t rate, uint32_t channels);
void sacl_protect_free(struct sacl_protect *);

/* From the thread that calls sacl_protect_process(). It glides there. */
void sacl_protect_set(struct sacl_protect *, const struct sacl_output *);
/* In place. Late by sacl_protect_latency() frames, protecting or not. */
void sacl_protect_process(struct sacl_protect *, float *frames, uint32_t count);
uint32_t sacl_protect_latency(const struct sacl_protect *);
/* By how many dB it turned the sound down, at most, since the last call. */
float sacl_protect_held(struct sacl_protect *);

#endif
