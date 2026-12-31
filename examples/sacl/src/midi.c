/* SPDX-License-Identifier: LGPL-2.1-only
 * midi.c - see midi.h. */
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "midi.h"

/* What the service takes and gives: LeptOS's <rat/midi.h>, which is not there
   on other systems, nor on a LeptOS older than the service. */
enum { LIST = 0x4D01, READ = 0x4D02, WRITE = 0x4D03 };
#define NOW UINT64_MAX
struct request { uint32_t op, id; uint64_t next; uint32_t wait_ms, count; };
struct device { uint32_t id, ins, outs, reserved; char name[64], where[24]; };
struct list { int64_t status; uint32_t count, reserved; struct device device[SACL_MIDI_DEVICES]; };
struct event { int64_t time; uint8_t packet[4]; uint32_t reserved; };
struct events { int64_t status; uint64_t next; uint32_t count, lost; struct event event[SACL_MIDI_MOST]; };
#define EVENTS_HEAD offsetof(struct events, event)

#ifdef __LeptOS__
#include <rat/abi.h>

static int64_t kernel(uint64_t n, uint64_t a, uint64_t b)
{
    int64_t r;
    __asm__ volatile("int $0x80" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(0), "c"(0) : "memory", "r8", "r9", "r10", "r11");
    return r;
}

static int service(const void *call, uint32_t size, void *answer, uint32_t room)
{
    struct rat_call c = { (uint64_t)call, size, (uint64_t)answer, room };
    const int64_t pid = kernel(SYS_LOOKUP, (uint64_t)"midi", 0);
    if (pid <= 0) return -1;
    const int64_t n = kernel(SYS_CALL, (uint64_t)pid, (uint64_t)&c);
    return n > room ? -1 : (int)n;
}
#else
static int service(const void *call, uint32_t size, void *answer, uint32_t room) { (void)call; (void)size; (void)answer; (void)room; return -1; }
#endif
int (*sacl_midi_service)(const void *, uint32_t, void *, uint32_t) = service;

int sacl_midi_list(struct sacl_midi_device *out, int most)
{
    const struct request r = { .op = LIST };
    struct list l;
    int n = 0;
    if (sacl_midi_service(&r, sizeof r, &l, sizeof l) != (int)sizeof l || l.status < 0) return 0;
    for (uint32_t i = 0; i < l.count && i < SACL_MIDI_DEVICES && n < most; i++, n++) {
        const struct device *d = &l.device[i];
        out[n] = (struct sacl_midi_device){ .id = d->id, .ins = d->ins, .outs = d->outs };
        memcpy(out[n].name, d->name, sizeof out[n].name - 1);
        memcpy(out[n].where, d->where, sizeof out[n].where - 1);
    }
    return n;
}

int sacl_midi_unpack(const uint8_t p[4], struct sacl_midi_event *e)
{
    static const uint8_t size[16] = { 0, 0, 2, 3, 3, 1, 2, 3, 3, 3, 3, 3, 2, 2, 3, 1 };
    const int code = p[0] & 15;
    if (!size[code]) return 0;
    e->cable = p[0] >> 4;
    e->size = size[code];
    e->piece = code == 4 || code == 6 || code == 7 || (code == 5 && p[1] == 0xF7);
    memcpy(e->byte, p + 1, 3);
    /* 15 is any single byte: one that is no message is a piece of a stream
       that some interfaces pass on as it is. */
    if (code == 15 && p[1] < 0xF8) e->piece = 1;
    return e->piece || p[1] & 0x80;
}

int sacl_midi_pack(int cable, const uint8_t *b, size_t count, uint8_t (*out)[4])
{
    int n = 0;
    const uint8_t c = (uint8_t)(cable << 4);
    for (size_t i = 0, k; i < count; i += k) {
        const uint8_t s = b[i];
        if (s < 0x80 || s == 0xF7 || s == 0xF4 || s == 0xF5) return -1;
        if (s == 0xF0) {
            for (k = 1; i + k < count && b[i + k] < 0x80; k++) { }
            if (i + k == count || b[i + k] != 0xF7) return -1;
            k++;
            for (size_t at = 0; at < k; at += 3, n++) {
                const size_t left = k - at, now = left < 3 ? left : 3;
                memset(out[n], 0, 4);
                out[n][0] = (uint8_t)(c | (left > 3 ? 4 : 4 + left));
                memcpy(out[n] + 1, b + i + at, now);
            }
            continue;
        }
        k = s >= 0xF0 ? (s == 0xF2 ? 3 : s == 0xF1 || s == 0xF3 ? 2 : 1) : (s & 0xF0) == 0xC0 || (s & 0xF0) == 0xD0 ? 2 : 3;
        if (i + k > count) return -1;
        memset(out[n], 0, 4);
        out[n][0] = (uint8_t)(c | (s >= 0xF8 ? 15 : s >= 0xF0 ? (k == 1 ? 5 : k) : s >> 4));
        for (size_t j = 0; j < k; j++) {
            if (j && b[i + j] >= 0x80) return -1;
            out[n][1 + j] = b[i + j];
        }
        n++;
    }
    return n;
}

int sacl_midi_read(struct sacl_midi_in *in, struct sacl_midi_event *out, int most, int ms)
{
    struct request r = { .op = READ, .id = in->id, .next = in->begun ? in->next : NOW };
    struct events e;
    int n = 0;
    if (!in->begun) {                   /* where "now" is; then wait from there */
        if (sacl_midi_service(&r, sizeof r, &e, sizeof e) < (int)EVENTS_HEAD || e.status < 0) return -1;
        in->next = r.next = e.next;
        in->begun = 1;
    }
    r.wait_ms = ms < 0 ? 0 : (uint32_t)ms;
    const int got = sacl_midi_service(&r, sizeof r, &e, sizeof e);
    if (got < (int)EVENTS_HEAD || e.status < 0 || e.count > SACL_MIDI_MOST || got < (int)(EVENTS_HEAD + e.count * sizeof e.event[0])) return -1;
    in->lost += e.lost;
    const uint64_t first = e.next - e.count;
    in->next = e.next;
    for (uint32_t i = 0; i < e.count; i++) {
        if (n == most) { in->next = first + i; break; }         /* the rest again, the next time */
        out[n].time = e.event[i].time;
        n += sacl_midi_unpack(e.event[i].packet, &out[n]);
    }
    return n;
}

int sacl_midi_write(uint32_t id, int cable, const uint8_t *bytes, size_t count)
{
    struct { struct request r; uint8_t packet[SACL_MIDI_MOST][4]; } call;
    struct events e;
    if (!count) return 0;
    if (cable < 0 || cable > 15 || count > 1 << 20) return -1;
    uint8_t (*packet)[4] = malloc((count + 1) * 4);
    int n = packet ? sacl_midi_pack(cable, bytes, count, packet) : -1, at = 0, idle = 0;
    while (at < n) {
        const int now = n - at < SACL_MIDI_MOST ? n - at : SACL_MIDI_MOST;
        call.r = (struct request){ .op = WRITE, .id = id, .count = (uint32_t)now };
        memcpy(call.packet, packet + at, (size_t)now * 4);
        if (sacl_midi_service(&call, (uint32_t)(sizeof call.r + (size_t)now * 4), &e, sizeof e) < (int)EVENTS_HEAD || e.status < 0 || e.count > (uint32_t)now) { n = -1; break; }
        at += (int)e.count;
        if (e.count) { idle = 0; continue; }
        if (++idle > 200) { n = -1; break; }    /* it has taken nothing for a second */
        nanosleep(&(struct timespec){ 0, 5000000 }, 0);
    }
    free(packet);
    return n < 0 ? -1 : 0;
}
