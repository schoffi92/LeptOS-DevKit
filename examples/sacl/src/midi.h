/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * midi.h - MIDI devices: keyboards, pads, foot controllers and interfaces on
 * USB. LeptOS's service "midi" has them; on other systems there are none yet.
 *
 * Any number of programs may read one device, and each gets everything. A
 * device that is pulled out is gone for good: put in again it is a new one.
 */
#ifndef SACL_MIDI_H
#define SACL_MIDI_H

#include <stddef.h>
#include <stdint.h>

#define SACL_MIDI_DEVICES 4
#define SACL_MIDI_MOST    64            /* events of one sacl_midi_read() */

struct sacl_midi_device {
    uint32_t id;
    uint32_t ins, outs;                 /* its plugs ("cables"), from it and to it */
    char name[64], where[24];           /* "Akai LPK25", "port 2" */
};

/* How many there are, at most `most` of them told. */
int sacl_midi_list(struct sacl_midi_device *, int most);

/* One MIDI message: size 1 to 3, and byte[0] is its status. Or a piece of a
   system exclusive one, 1 to 3 bytes: the first piece begins with F0, the last
   ends with F7. */
struct sacl_midi_event {
    int64_t time;                       /* when it came, ns; the clock of LeptOS */
    uint8_t cable, size, piece, byte[3];
};

/* Where a reader is. {id} at first: it begins with what comes from then on. */
struct sacl_midi_in {
    uint32_t id;
    int begun;
    uint64_t next;
    uint32_t lost;                      /* events that came faster than they were read, in all */
};

/* Waits up to `ms`, 1000 at most, until there is something. How many; 0: none
   came; -1: the device is gone. Any thread, one at a time for each reader. */
int sacl_midi_read(struct sacl_midi_in *, struct sacl_midi_event *, int most, int ms);

/* Whole messages, one after another, each with its status. 0, or -1: the device is
   gone, does not take them, or they are not MIDI. */
int sacl_midi_write(uint32_t id, int cable, const uint8_t *bytes, size_t count);

/* USB MIDI's packets of four bytes, for the above. sacl_midi_pack(): the
   packets, at most count + 1 of them; -1: not whole messages. */
int sacl_midi_unpack(const uint8_t packet[4], struct sacl_midi_event *);   /* 0: it is nothing */
int sacl_midi_pack(int cable, const uint8_t *bytes, size_t count, uint8_t (*packet)[4]);

/* For tests: who answers instead of the service. The bytes of the answer, or
   less than 0. */
extern int (*sacl_midi_service)(const void *call, uint32_t size, void *answer, uint32_t room);

#endif
