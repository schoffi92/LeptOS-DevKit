/* SPDX-License-Identifier: GPL-2.0-only
 *
 * midi.c - sacl-midi: which MIDI devices there are, what comes from one, and
 * what to send to one.
 *
 *   sacl-midi                       the devices
 *   sacl-midi listen [DEVICE]       what comes, a line each, until Ctrl+C;
 *                                   DEVICE: its number in the list (first: 1)
 *   sacl-midi send DEVICE[:PLUG] 90 3c 40 ...    messages, in hexadecimal
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "midi.h"

static void print(const struct sacl_midi_event *e)
{
    static const char *const names[] = { "note off", "note", "key pressure", "control", "program", "pressure", "bend" };
    const int s = e->byte[0], a = e->byte[1], b = e->byte[2];
    printf("%10.3f  %d  ", (double)e->time / 1e9, e->cable + 1);
    for (int i = 0; i < 3; i++) if (i < e->size) printf("%02x ", e->byte[i]); else printf("   ");
    if (e->piece) printf(" (system exclusive)");
    else if (s < 0xF0) {
        printf(" %s ", names[(s >> 4) - 8]);
        if (s >> 4 == 14) printf("%d", (a | b << 7) - 8192); else if (e->size == 3) printf("%d: %d", a, b); else printf("%d", a);
        printf(", channel %d", (s & 15) + 1);
    }
    putchar('\n');
    fflush(stdout);
}

int main(int argc, char **argv)
{
    struct sacl_midi_device d[SACL_MIDI_DEVICES];
    const int n = sacl_midi_list(d, SACL_MIDI_DEVICES), which = argc > 2 ? atoi(argv[2]) : 1;
    if (argc == 1) {
        for (int i = 0; i < n; i++) printf("%d  %s (%s): %u in, %u out\n", i + 1, d[i].name, d[i].where, d[i].ins, d[i].outs);
        if (!n) puts("There is no MIDI device");
        return 0;
    }
    const int listen = !strcmp(argv[1], "listen") && argc < 4;
    if (!listen && (strcmp(argv[1], "send") || argc < 4)) { fprintf(stderr, "usage: sacl-midi [listen [DEVICE] | send DEVICE[:PLUG] BYTE...]\n"); return 2; }
    if (which < 1 || which > n) { fprintf(stderr, "sacl-midi: there is no device %d\n", which); return 1; }
    const uint32_t id = d[which - 1].id;
    if (listen) {
        struct sacl_midi_in in = { .id = id };
        struct sacl_midi_event e[SACL_MIDI_MOST];
        uint32_t lost = 0;
        for (int k; (k = sacl_midi_read(&in, e, SACL_MIDI_MOST, 1000)) >= 0;) {
            if (in.lost != lost) { printf("(%u lost)\n", in.lost - lost); lost = in.lost; }
            for (int i = 0; i < k; i++) print(&e[i]);
        }
        fprintf(stderr, "sacl-midi: %s is gone\n", d[which - 1].name);
        return 1;
    }
    uint8_t *b = malloc((size_t)argc);
    const char *plug = strchr(argv[2], ':');
    if (!b) return 1;
    for (int i = 3; i < argc; i++) {
        char *end;
        const long v = strtol(argv[i], &end, 16);
        if (*end || end == argv[i] || v < 0 || v > 255) { fprintf(stderr, "sacl-midi: %s: not a byte\n", argv[i]); return 2; }
        b[i - 3] = (uint8_t)v;
    }
    if (plug && (atoi(plug + 1) < 1 || atoi(plug + 1) > (int)d[which - 1].outs)) { fprintf(stderr, "sacl-midi: it has no such plug\n"); return 1; }
    if (sacl_midi_write(id, plug ? atoi(plug + 1) - 1 : 0, b, (size_t)argc - 3)) { fprintf(stderr, "sacl-midi: it did not take that\n"); return 1; }
    return 0;
}
