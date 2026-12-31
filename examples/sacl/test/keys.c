/* SPDX-License-Identifier: GPL-2.0-only
 * keys.c - stands in for LeptOS's MIDI service in the simulator: one device,
 * and what it "sends" is what is appended to /tmp/midi, 4 bytes a packet. It
 * is there as long as that file is. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <rat/abi.h>

static int64_t kernel(uint64_t n, uint64_t a, uint64_t b)
{
    int64_t r;
    __asm__ volatile("int $0x80" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(0), "c"(0) : "memory", "r8", "r9", "r10", "r11");
    return r;
}

struct request { uint32_t op, id; uint64_t next; uint32_t wait_ms, count; };
static struct { int64_t status; uint32_t count, reserved; struct { uint32_t id, ins, outs, reserved; char name[64], where[24]; } d[4]; } list;
static struct { int64_t status; uint64_t next; uint32_t count, lost; struct { int64_t time; uint8_t packet[4]; uint32_t reserved; } event[64]; } events;

static int64_t have(void) { struct stat st; return stat("/tmp/midi", &st) ? -1 : (int64_t)st.st_size / 4; }

int main(void)
{
    static uint8_t call[4096];
    if (kernel(SYS_REGISTER, (uint64_t)"midi", 0) < 0) { fprintf(stderr, "keys: cannot be \"midi\"\n"); return 1; }
    for (;;) {
        struct request r = { 0 };
        struct rat_accept a = { .buffer = (uint64_t)call, .buffer_len = sizeof call, .flags = RAT_ACCEPT_TID };
        if (kernel(SYS_ACCEPT, (uint64_t)&a, 0) < 0) continue;
        memcpy(&r, call, sizeof r);
        memset(&events, 0, sizeof events);
        memset(&list, 0, sizeof list);
        struct rat_reply answer = { (uint64_t)&events, 24 };
        if (r.op == 0x4D01) {
            list.count = have() >= 0;
            list.d[0].id = list.d[0].ins = list.d[0].outs = 1;
            strcpy(list.d[0].name, "Pretend Keys");
            answer = (struct rat_reply){ (uint64_t)&list, sizeof list };
        } else {
            int64_t n = have();
            for (int i = 0; i < 5 && n >= 0 && r.next == (uint64_t)n && r.wait_ms; i++) { nanosleep(&(struct timespec){ 0, 10000000 }, 0); n = have(); }
            FILE *f = n > 0 ? fopen("/tmp/midi", "rb") : 0;
            if (n < 0) events.status = RAT_ENOENT;
            else if (r.next > (uint64_t)n) r.next = (uint64_t)n;
            if (f) {
                fseek(f, (long)r.next * 4, SEEK_SET);
                struct timespec t;
                clock_gettime(CLOCK_MONOTONIC, &t);
                while (events.count < 64 && fread(events.event[events.count].packet, 4, 1, f) == 1) events.event[events.count++].time = (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
                fclose(f);
            }
            events.next = r.next + events.count;
            answer.len = 24 + events.count * 16;
        }
        kernel(SYS_REPLY, RAT_REPLY_TO_THREAD | a.client_tid, (uint64_t)&answer);
    }
}
