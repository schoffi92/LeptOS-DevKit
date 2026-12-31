/* portmidi.c - as much of PortMidi as Jackdaw uses, on LeptOS's MIDI devices:
 * by SACL's code for them (sacl/midi.c, a copy of its src/midi.c).
 *
 * Each plug of a device is one PortMidi device for each direction. An input
 * has a thread that reads it: Pm_Read is called from the sound's, and must not
 * wait. The list is made by Pm_Initialize. A device that is pulled out and put
 * in again goes on, found by its name. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "portmidi.h"
#include "porttime.h"
#include "sacl/midi.h"

#define MOST 32
#define RING 4096       /* events that wait to be read; a power of two */

struct stream {
    int device;
    pthread_t thread;
    int ending;
    pthread_mutex_t lock;
    unsigned in, out;
    PmEvent ring[RING];
};

static struct { PmDeviceInfo info; char name[80], found[64]; int cable; struct stream *stream; } devices[MOST];
static int count;

static int64_t now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static int64_t first(void) {
    static int64_t at;
    if (!at) at = now();
    return at;
}

PtTimestamp Pt_Time(void) { const int64_t f = first(); return (PtTimestamp)((now() - f) / 1000000); }

static void add(const struct sacl_midi_device *d, int cable, int plugs, int input) {
    if (count == MOST) return;
    snprintf(devices[count].found, sizeof devices[count].found, "%s", d->name);
    snprintf(devices[count].name, sizeof devices[count].name, plugs > 1 ? "%s, plug %d" : "%s", d->name, cable + 1);
    devices[count].cable = cable;
    devices[count].info = (PmDeviceInfo){ 200, "LeptOS", devices[count].name, input, !input, 0, 0 };
    count++;
}

PmError Pm_Initialize(void) {
    struct sacl_midi_device d[SACL_MIDI_DEVICES];
    first();
    if (count) return pmNoError;
    const int n = sacl_midi_list(d, SACL_MIDI_DEVICES);
    for (int i = 0; i < n; i++) {
        for (unsigned k = 0; k < d[i].ins; k++) add(&d[i], (int)k, (int)d[i].ins, 1);
        for (unsigned k = 0; k < d[i].outs; k++) add(&d[i], (int)k, (int)d[i].outs, 0);
    }
    return pmNoError;
}

PmError Pm_Terminate(void) {
    for (int i = 0; i < count; i++) if (devices[i].stream) Pm_Close(devices[i].stream);
    count = 0;
    return pmNoError;
}

int Pm_CountDevices(void) { return count; }
const PmDeviceInfo *Pm_GetDeviceInfo(PmDeviceID id) { return id >= 0 && id < count ? &devices[id].info : NULL; }
const char *Pm_GetErrorText(PmError e) { return e == pmNoError ? "" : e == pmInvalidDeviceId ? "no such MIDI device" : "the MIDI device does not answer"; }

/* The device's id now; 0: it is not there. */
static uint32_t find(int device) {
    struct sacl_midi_device d[SACL_MIDI_DEVICES];
    const int n = sacl_midi_list(d, SACL_MIDI_DEVICES);
    for (int i = 0; i < n; i++) if (!strcmp(d[i].name, devices[device].found)) return d[i].id;
    return 0;
}

static void *reader(void *data) {
    struct stream *s = data;
    struct sacl_midi_event e[SACL_MIDI_MOST];
    struct sacl_midi_in in = { 0 };
    for (;;) {
        pthread_mutex_lock(&s->lock);
        const int ending = s->ending;
        pthread_mutex_unlock(&s->lock);
        if (ending) return NULL;
        if (!in.id) {
            in = (struct sacl_midi_in){ .id = find(s->device) };
            if (!in.id) nanosleep(&(struct timespec){ 0, 200000000 }, NULL);
            continue;
        }
        const int n = sacl_midi_read(&in, e, SACL_MIDI_MOST, 200);
        if (n < 0) { in.id = 0; continue; }
        pthread_mutex_lock(&s->lock);
        for (int i = 0; i < n; i++) {
            /* Notes, knobs, wheels: no clocks, no system exclusive ones. */
            if (e[i].piece || e[i].byte[0] >= 0xF0 || e[i].cable != devices[s->device].cable || s->in - s->out == RING) continue;
            /* A key let go is for many keyboards one pressed with no
               strength, which Jackdaw does not know. */
            const int off = e[i].byte[0] >> 4 == 9 && !e[i].byte[2];
            s->ring[s->in++ % RING] = (PmEvent){ Pm_Message(off ? e[i].byte[0] - 0x10 : e[i].byte[0], e[i].byte[1], e[i].size > 2 ? e[i].byte[2] : 0),
                                                 (PmTimestamp)((e[i].time - first()) / 1000000) };
        }
        pthread_mutex_unlock(&s->lock);
    }
}

static PmError open_device(PmStream **stream, PmDeviceID d, int input) {
    *stream = NULL;
    if (d < 0 || d >= count || devices[d].info.input != input || devices[d].stream) return pmInvalidDeviceId;
    struct stream *s = calloc(1, sizeof *s);
    if (!s) return pmHostError;
    s->device = d;
    pthread_mutex_init(&s->lock, NULL);
    if (input && pthread_create(&s->thread, NULL, reader, s)) { free(s); return pmHostError; }
    devices[d].stream = s;
    devices[d].info.opened = 1;
    *stream = s;
    return pmNoError;
}

PmError Pm_OpenInput(PmStream **s, PmDeviceID d, void *a, int32_t n, PmTimeProcPtr t, void *i) {
    (void)a; (void)n; (void)t; (void)i;
    return open_device(s, d, 1);
}

PmError Pm_OpenOutput(PmStream **s, PmDeviceID d, void *a, int32_t n, PmTimeProcPtr t, void *i, int32_t l) {
    (void)a; (void)n; (void)t; (void)i; (void)l;
    return open_device(s, d, 0);
}

PmError Pm_Close(PmStream *stream) {
    struct stream *s = stream;
    if (!s) return pmNoError;
    if (devices[s->device].info.input) {
        pthread_mutex_lock(&s->lock);
        s->ending = 1;
        pthread_mutex_unlock(&s->lock);
        pthread_join(s->thread, NULL);
    }
    devices[s->device].stream = NULL;
    devices[s->device].info.opened = 0;
    pthread_mutex_destroy(&s->lock);
    free(s);
    return pmNoError;
}

int Pm_Read(PmStream *stream, PmEvent *events, int32_t length) {
    struct stream *s = stream;
    int n = 0;
    if (!s) return pmInvalidDeviceId;
    pthread_mutex_lock(&s->lock);
    while (n < length && s->out != s->in) events[n++] = s->ring[s->out++ % RING];
    pthread_mutex_unlock(&s->lock);
    return n;
}

PmError Pm_Write(PmStream *stream, PmEvent *events, int32_t length) {
    struct stream *s = stream;
    const uint32_t id = s ? find(s->device) : 0;
    if (!id) return pmHostError;
    for (int32_t i = 0; i < length; i++) {
        const uint8_t b[3] = { (uint8_t)Pm_MessageStatus(events[i].message), (uint8_t)Pm_MessageData1(events[i].message), (uint8_t)Pm_MessageData2(events[i].message) };
        const int kind = b[0] >> 4;
        if (sacl_midi_write(id, devices[s->device].cable, b, kind == 0xC || kind == 0xD ? 2 : 3)) return pmHostError;
    }
    return pmNoError;
}
