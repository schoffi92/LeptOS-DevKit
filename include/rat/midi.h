#pragma once

#include <stdint.h>

/*
 * Protocol of the service "midi": USB MIDI keyboards, pads, foot controllers
 * and interfaces (xhcid, src/user/programs/xhcid/midi.c; docs/usb.md, "MIDI").
 *
 * What goes to and fro are USB MIDI's own packets of four bytes: the cable
 * (which of a device's plugs, from 0) in the upper half of the first byte, a
 * code in its lower half that says how many of the other three count, and
 * these three. See midi_bytes.
 *
 * Any number of programs may read a device, and each gets everything: a
 * reader says with every call from which event on (they are numbered), so the
 * service remembers nothing about it. Everybody may ask.
 *
 * All calls begin with a struct midi_request. The replies begin with the
 * status: 0, or a negative RAT_E* code.
 */
#define MIDI_NAME       "midi"
#define MIDI_DEVICES    4
#define MIDI_EVENTS_MAX 64          /* in one reply */
#define MIDI_WAIT_MAX   1000        /* ms */
#define MIDI_NOW        UINT64_MAX

/* (The numbers are apart from rat/usb.h's: the same program serves both.) */
enum midi_op {
    MIDI_LIST  = 0x4D01,    /* the devices: struct midi_list */
    MIDI_READ  = 0x4D02,    /* device `id`: the events from number `next` on;
                               none yet: the reply waits, wait_ms at most
                               (MIDI_WAIT_MAX), and has none then. MIDI_NOW:
                               none, at once, and the number of the next one.
                               RAT_ENOENT: the device has gone; RAT_EFULL:
                               too many wait already */
    MIDI_WRITE = 0x4D03,    /* `count` packets for device `id` follow; the
                               reply's count: how many it took, from the
                               first on (the rest: later again) */
};

struct midi_request {
    uint32_t op;
    uint32_t id;            /* READ, WRITE: the device's */
    uint64_t next;          /* READ */
    uint32_t wait_ms;       /* READ */
    uint32_t count;         /* WRITE: packets after this, at most MIDI_EVENTS_MAX */
};

struct midi_device {
    uint32_t id;            /* new for every device that comes: never used again */
    uint32_t ins, outs;     /* cables from it, and to it; 0: none */
    uint32_t reserved;
    char name[64];          /* "Akai LPK25" */
    char where[24];         /* the USB port: "port 5.2" */
};

struct midi_list {
    int64_t  status;
    uint32_t count, reserved;
    struct midi_device device[MIDI_DEVICES];
};

struct midi_event {
    int64_t time;           /* when it came: sys_clock, ns */
    uint8_t packet[4];
    uint32_t reserved;
};

struct midi_events {        /* the reply to READ and WRITE; only `count` events are sent */
    int64_t  status;
    uint64_t next;          /* READ: say this the next time */
    uint32_t count;
    uint32_t lost;          /* READ: events before these that came and went unread */
    struct midi_event event[MIDI_EVENTS_MAX];
};

/* How many of a packet's bytes 1 to 3 are MIDI; 0: it is none. */
static inline int midi_bytes(const uint8_t *packet)
{
    static const uint8_t n[16] = { 0, 0, 2, 3, 3, 1, 2, 3, 3, 3, 3, 3, 2, 2, 3, 1 };
    return n[packet[0] & 15];
}
