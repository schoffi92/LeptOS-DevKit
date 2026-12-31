/* SPDX-License-Identifier: GPL-2.0-only
 * test_midi.c PACKS CACHE - MIDI: the packets, a service of our own instead of
 * LeptOS's, a board's links, and app/midi_in.c's threads. */
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "board.h"
#include "midi.h"
#include "midi_in.h"
#include "player.h"

static int bad;
static char told[2000];
static void check(const char *what, int ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); if (!ok && told[0]) printf("  told: %s\n", told); bad += !ok; }
static void nap(long ms) { nanosleep(&(struct timespec){ ms / 1000, ms % 1000 * 1000000 }, 0); }
static void say(void *u, const char *w) { (void)u; if (strlen(told) + strlen(w) + 2 < sizeof told) { strcat(told, w); strcat(told, "|"); } }

static pthread_mutex_t rest = PTHREAD_MUTEX_INITIALIZER;
void player_lock(void) { pthread_mutex_lock(&rest); }
void player_unlock(void) { pthread_mutex_unlock(&rest); }

/* ---- The service: as rat/midi.h has it --------------------------------------------- */

struct request { uint32_t op, id; uint64_t next; uint32_t wait_ms, count; };
struct device { uint32_t id, ins, outs, reserved; char name[64], where[24]; };
struct event { int64_t time; uint8_t packet[4]; uint32_t reserved; };
struct events { int64_t status; uint64_t next; uint32_t count, lost; struct event event[64]; };
#define HEAD ((uint32_t)offsetof(struct events, event))

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static uint32_t present = 1;            /* its id; 0: none */
static uint8_t came[4096][4], went[4096][4];
static uint32_t ncame, nwent, takes = 64, oldest;

static int service(const void *call, uint32_t size, void *answer, uint32_t room)
{
    struct request r;
    memcpy(&r, call, sizeof r);
    if (r.op == 0x4D01) {
        struct { int64_t status; uint32_t count, reserved; struct device d[4]; } l = { 0 };
        pthread_mutex_lock(&lock);
        l.count = present != 0;
        l.d[0] = (struct device){ present, 1, 1, 0, "Keys", "port 1" };
        pthread_mutex_unlock(&lock);
        if (room < sizeof l) return -1;
        memcpy(answer, &l, sizeof l);
        return sizeof l;
    }
    struct events e = { 0 };
    for (int waited = 0;; waited++) {
        pthread_mutex_lock(&lock);
        if (r.id != present) e.status = -8;
        else if (r.op == 0x4D02) {
            uint32_t at = r.next > ncame ? ncame : (uint32_t)r.next;
            if (at < oldest) { e.lost = oldest - at; at = oldest; }
            for (; at < ncame && e.count < 64; at++) memcpy(e.event[e.count++].packet, came[at], 4);
            e.next = at;
        } else {
            e.count = r.count < takes ? r.count : takes;
            if (size != sizeof r + r.count * 4) e.status = -1;
            memcpy(went[nwent], (const uint8_t *)call + sizeof r, e.count * 4);
            nwent += e.count;
        }
        pthread_mutex_unlock(&lock);
        if (r.op != 0x4D02 || e.count || e.status || r.next == UINT64_MAX || waited >= (int)r.wait_ms) break;
        nap(1);
    }
    memcpy(answer, &e, HEAD + (r.op == 0x4D02 ? e.count * sizeof e.event[0] : 0));
    return (int)(HEAD + (r.op == 0x4D02 ? e.count * sizeof e.event[0] : 0));
}

static void play(const uint8_t *b, size_t n)
{
    pthread_mutex_lock(&lock);
    const int k = sacl_midi_pack(0, b, n, came + ncame);
    if (k > 0) ncame += (uint32_t)k;
    pthread_mutex_unlock(&lock);
}
#define PLAY(...) play((const uint8_t[]){ __VA_ARGS__ }, sizeof (const uint8_t[]){ __VA_ARGS__ })

/* ---- Packets -------------------------------------------------------------------------- */

static int there_and_back(const uint8_t *b, size_t n, int packets)
{
    uint8_t p[64][4], out[256];
    size_t k = 0;
    struct sacl_midi_event e;
    const int count = sacl_midi_pack(3, b, n, p);
    for (int i = 0; i < count; i++) {
        if (!sacl_midi_unpack(p[i], &e) || e.cable != 3) return 0;
        memcpy(out + k, e.byte, e.size);
        k += e.size;
    }
    return count == packets && k == n && !memcmp(out, b, n);
}
#define SAME(packets, ...) there_and_back((const uint8_t[]){ __VA_ARGS__ }, sizeof (const uint8_t[]){ __VA_ARGS__ }, packets)
#define REFUSED(...) (sacl_midi_pack(0, (const uint8_t[]){ __VA_ARGS__ }, sizeof (const uint8_t[]){ __VA_ARGS__ }, p) == -1)

static void packets(void)
{
    uint8_t p[64][4];
    struct sacl_midi_event e;
    check("every kind of message goes into packets and comes back", SAME(9, 0x90, 60, 64, 0x80, 60, 0, 0xA0, 1, 2, 0xB0, 7, 100, 0xC0, 5, 0xD0, 9, 0xE0, 0, 64, 0xF8, 0xF6));
    check("system messages of 2 and 3 bytes", SAME(3, 0xF2, 1, 2, 0xF1, 3, 0xF3, 4));
    check("system exclusive ones: 2 to 7 bytes", SAME(1, 0xF0, 0xF7) && SAME(1, 0xF0, 1, 0xF7) && SAME(2, 0xF0, 1, 2, 0xF7) && SAME(2, 0xF0, 1, 2, 3, 0xF7) && SAME(2, 0xF0, 1, 2, 3, 4, 0xF7) && SAME(3, 0xF0, 1, 2, 3, 4, 5, 0xF7));
    check("what is no MIDI is refused", REFUSED(60) && REFUSED(0x90, 60) && REFUSED(0x90, 60, 0x80) && REFUSED(0xF0, 1, 2) && REFUSED(0xF0, 1, 0x90) && REFUSED(0xF7) && REFUSED(0xF4));
    check("the packets are USB's", sacl_midi_pack(1, (const uint8_t[]){ 0x92, 1, 2 }, 3, p) == 1 && !memcmp(p[0], "\x19\x92\x01\x02", 4));
    check("an empty packet is nothing", !sacl_midi_unpack((const uint8_t[]){ 0, 0, 0, 0 }, &e) && !sacl_midi_unpack((const uint8_t[]){ 9, 1, 2, 3 }, &e));
    check("the end of a system exclusive one is no message", sacl_midi_unpack((const uint8_t[]){ 5, 0xF7, 0, 0 }, &e) && e.piece && sacl_midi_unpack((const uint8_t[]){ 5, 0xF6, 0, 0 }, &e) && !e.piece);
}

static void device(void)
{
    struct sacl_midi_device d[4];
    struct sacl_midi_event e[64];
    struct sacl_midi_in in = { .id = 1 }, other = { .id = 1 };
    static uint8_t big[2000];
    int n = 0;
    sacl_midi_service = service;
    check("the device", sacl_midi_list(d, 4) == 1 && d[0].id == 1 && !strcmp(d[0].name, "Keys") && d[0].outs == 1 && sacl_midi_list(d, 0) == 0);
    PLAY(0x90, 1, 1);
    check("a reader begins with what comes from now on", sacl_midi_read(&in, e, 64, 0) == 0);
    PLAY(0x90, 60, 64, 0xB0, 7, 9);
    check("then gets it", sacl_midi_read(&in, e, 64, 0) == 2 && e[0].byte[1] == 60 && e[1].byte[0] == 0xB0);
    for (int i = 0; i < 200; i++) PLAY(0x90, (uint8_t)(i & 127), 1);
    int good = 1;
    for (int k; (k = sacl_midi_read(&in, e, 7, 0)) > 0;) for (int i = 0; i < k; i++) good &= e[i].byte[1] == (n++ & 127);
    check("200, by sevens, in order", good && n == 200 && !in.lost);
    sacl_midi_read(&other, e, 64, 0);
    for (int i = 0; i < 20; i++) PLAY(0xF8);
    oldest = ncame - 5;
    check("too slow: how many were lost", sacl_midi_read(&in, e, 64, 0) == 5 && in.lost == 15);
    check("and the other reader's own", sacl_midi_read(&other, e, 3, 0) == 3 && sacl_midi_read(&other, e, 64, 0) == 2 && other.lost == 15);
    memset(big, 5, sizeof big);
    big[0] = 0xF0; big[sizeof big - 1] = 0xF7;
    takes = 10;
    size_t same = 0;
    check("a long one is sent in parts", !sacl_midi_write(1, 0, big, sizeof big) && nwent == 667);
    for (uint32_t i = 0; i < nwent; i++) { struct sacl_midi_event x; if (sacl_midi_unpack(went[i], &x)) for (int k = 0; k < x.size; k++) same += x.byte[k] == big[same]; }
    check("whole", same == sizeof big);
    takes = 0;
    check("one that takes nothing: given up", sacl_midi_write(1, 0, (const uint8_t[]){ 0xF8 }, 1) == -1);
    takes = 64;
    check("no such device", sacl_midi_write(2, 0, (const uint8_t[]){ 0xF8 }, 1) == -1);
    present = 0;
    check("pulled out", sacl_midi_read(&in, e, 64, 100) == -1 && sacl_midi_list(d, 4) == 0);
    present = 2;
}

/* ---- Links ------------------------------------------------------------------------------- */

static struct sacl_board *B;
#define PEDAL(id, name) "{\"id\":\"" id "\",\"pedal\":\"" name "\",\"version\":\"1.0\",\"on\":true}"
#define BOARD(midi) "{\"format\":1,\"kind\":\"board\",\"name\":\"T\",\"pedals\":[" PEDAL("b", "cleanboost") "," PEDAL("eq", "equalizer") "," PEDAL("loop", "looper4") "," PEDAL("gone", "nobody-has-it") "],\"midi\":[" midi "]}"

static const char *open_text(const char *s) { told[0] = 0; return sacl_board_open(B, s, strlen(s)); }
static float get(const char *id, const char *what) { float x = -999; sacl_board_get(B, id, what, &x); return x; }
static int on(const char *id) { struct sacl_board_pedal p; for (uint32_t i = 0; sacl_board_look(B, i, &p); i++) if (!strcmp(p.id, id)) return p.on; return -1; }
static int midi(int a, int b, int c) { return sacl_board_midi(B, (const uint8_t[]){ (uint8_t)a, (uint8_t)b, (uint8_t)c }, 3); }
static int is(const char *got, const char *want) { int same = want ? got && !strcmp(got, want) : !got; if (!same) printf("  got: %s\n", got ? got : "(fine)"); return same; }
static const char *add(struct sacl_link l) { return sacl_board_link(B, &l); }

static void links(void)
{
    struct sacl_link l[4];
    char *a, *b = 0;
    if (!is(open_text(BOARD("")), 0)) { bad++; return; }
    told[0] = 0;
    check("a knob's link", is(add((struct sacl_link){ .number = 74, .channel = 2, .id = "eq", .what = "eq.hz125", .step = 1 }), 0));
    check("another channel's is not it", midi(0xB0, 74, 127) == 0 && get("eq", "eq.hz125") == 0);
    check("nor another knob", midi(0xB1, 75, 127) == 0);
    check("it: to the highest, the lowest, between", midi(0xB1, 74, 127) == 1 && get("eq", "eq.hz125") == 15 && midi(0xB1, 74, 0) == 1 && get("eq", "eq.hz125") == -15 && midi(0xB1, 74, 64) && fabsf(get("eq", "eq.hz125") - 0.1f) < 0.05f);
    check("from the higher to the lower, on any channel", is(add((struct sacl_link){ .number = 10, .id = "eq", .what = "eq.hz250", .part = 1, .low = 6, .high = -6 }), 0) && midi(0xB9, 10, 0) && get("eq", "eq.hz250") == 6 && midi(0xB3, 10, 127) && get("eq", "eq.hz250") == -6);
    check("a pitch wheel: its middle is the middle", is(add((struct sacl_link){ .from = SACL_LINK_BEND, .id = "eq", .what = "eq.hz500" }), 0) && midi(0xE0, 0, 0) && get("eq", "eq.hz500") == -15 && midi(0xE0, 0, 64) && get("eq", "eq.hz500") == 0 && midi(0xE0, 127, 127) && get("eq", "eq.hz500") == 15);
    check("a foot switch turns a pedal off and on", is(add((struct sacl_link){ .number = 64, .id = "b" }), 0) && midi(0xB0, 64, 127) && on("b") == 0 && midi(0xB0, 64, 127) && on("b") == 0 && midi(0xB0, 64, 0) && on("b") == 0 && midi(0xB0, 64, 127) && on("b") == 1);
    check("or as long as it is down", is(add((struct sacl_link){ .number = 65, .id = "eq", .hold = 1 }), 0) && midi(0xB0, 65, 0) && on("eq") == 0 && midi(0xB0, 65, 100) && on("eq") == 1 && midi(0xB0, 65, 0) && on("eq") == 0);
    check("a program change, each time", is(add((struct sacl_link){ .from = SACL_LINK_PROGRAM, .number = 3, .id = "eq" }), 0) && sacl_board_midi(B, (const uint8_t[]){ 0xC0, 3 }, 2) == 1 && on("eq") == 1 && sacl_board_midi(B, (const uint8_t[]){ 0xC0, 3 }, 2) == 1 && on("eq") == 0);
    check("a key goes through a slot's states: Recording, Active, Inactive", is(add((struct sacl_link){ .from = SACL_LINK_NOTE, .number = 36, .id = "loop", .what = "looper.slot1", .step = -1 }), 0) &&
          midi(0x90, 36, 90) && get("loop", "looper.slot1") == 2 && midi(0x80, 36, 0) && get("loop", "looper.slot1") == 2 && midi(0x90, 36, 1) && get("loop", "looper.slot1") == 1 && midi(0x90, 36, 0) && midi(0x90, 36, 1) && get("loop", "looper.slot1") == 0);
    check("a held one is on while it is held", is(add((struct sacl_link){ .from = SACL_LINK_NOTE, .number = 38, .id = "loop", .what = "looper.overdub", .hold = 1 }), 0) && midi(0x90, 38, 1) && get("loop", "looper.overdub") == 1 && midi(0x80, 38, 64) && get("loop", "looper.overdub") == 0);
    check("a key's strength turns a knob, and it stays there", is(add((struct sacl_link){ .from = SACL_LINK_NOTE, .number = 40, .id = "loop", .what = "looper.dry" }), 0) && midi(0x90, 40, 127) && get("loop", "looper.dry") == 1 && midi(0x90, 40, 32) && fabsf(get("loop", "looper.dry") - 0.25f) < 0.01f && midi(0x80, 40, 0) && fabsf(get("loop", "looper.dry") - 0.25f) < 0.01f);
    check("one key for two settings", is(add((struct sacl_link){ .from = SACL_LINK_NOTE, .number = 40, .id = "loop", .what = "looper.volume1" }), 0) && midi(0x90, 40, 127) == 2);
    check("a trigger", is(add((struct sacl_link){ .from = SACL_LINK_NOTE, .number = 41, .id = "loop", .what = "looper.clear1" }), 0) && midi(0x90, 41, 127) == 1);
    check("links that cannot be", is(add((struct sacl_link){ .id = "nobody" }), "no such pedal on the board") && is(add((struct sacl_link){ .id = "eq", .what = "eq.hz1" }), "no such setting") &&
          is(add((struct sacl_link){ .id = "loop", .what = "looper.filled1" }), "it is not a setting that MIDI can turn") && is(add((struct sacl_link){ .id = "loop", .what = "looper.file1" }), "it is not a setting that MIDI can turn") &&
          is(add((struct sacl_link){ .from = SACL_LINK_PROGRAM, .id = "eq", .what = "eq.hz125" }), "a program change turns no knob") && is(add((struct sacl_link){ .from = SACL_LINK_BEND, .id = "eq" }), "a pitch wheel turns nothing on") &&
          is(add((struct sacl_link){ .number = 123, .id = "eq" }), "there is no such MIDI message") && is(add((struct sacl_link){ .id = "eq", .what = "eq.hz125", .part = 1, .high = 99 }), "it goes further than the setting"));
    check("they are counted", sacl_board_links(B, 0, 0, l, 4) == 11 && sacl_board_links(B, "eq", 0, 0, 0) == 5 && sacl_board_links(B, "eq", "", l, 4) == 2 && l[0].hold && l[1].from == SACL_LINK_PROGRAM);

    a = sacl_board_text(B);
    check("written and read again: the same", a && is(open_text(a), 0) && (b = sacl_board_text(B)) && !strcmp(a, b) && sacl_board_links(B, 0, 0, 0, 0) == 11 && !strstr(told, "midi"));
    free(a); free(b);
    check("and they work", midi(0xB9, 10, 0) == 1 && get("eq", "eq.hz250") == 6);
    check("a pedal's go with it", !sacl_board_remove(B, "eq") && sacl_board_links(B, 0, 0, 0, 0) == 6 && midi(0xB9, 10, 0) == 0);
    sacl_board_unlink(B, "loop", "looper.dry");
    check("and one by itself", midi(0x90, 40, 127) == 1 && sacl_board_links(B, "loop", 0, 0, 0) == 4);
    check("a board without any has none in its file", !open_text(BOARD("")) && (a = sacl_board_text(B)) && !strstr(a, "midi") && sacl_board_links(B, 0, 0, 0, 0) == 0);
    free(a);

    check("a missing pedal's are kept", !open_text(BOARD("{\"control\":1,\"pedal\":\"gone\",\"set\":\"x.y\"}")) && !strstr(told, "midi") && (a = sacl_board_text(B)) && strstr(a, "x.y") && midi(0xB0, 1, 1) == 1);
    free(a);
    check("what is no link is left out, and said", !open_text(BOARD("{\"control\":1,\"note\":2,\"pedal\":\"b\"},7,{\"control\":1.5,\"pedal\":\"b\"},{\"control\":200,\"pedal\":\"b\"},{\"control\":1,\"pedal\":\"b\",\"from\":1},{\"control\":1,\"pedal\":\"b\",\"set\":\"\"},{\"bend\":1,\"pedal\":\"b\"},{\"control\":9,\"pedal\":\"b\"}")) &&
          sacl_board_links(B, 0, 0, l, 4) == 1 && l[0].number == 9 && strstr(told, "midi: a link that is none") && strstr(told, "there is no such MIDI message"));
    const struct sacl_param f = { .min = 20, .max = 20000 };
    check("a frequency: half way is between, by ear", fabsf(sacl_param_at(&f, 0.5f) - 632) < 1 && fabsf(sacl_param_part(&f, 632.5f) - 0.5f) < 0.001f && sacl_param_at(&f, 2) == 20000 && sacl_param_part(&f, 1) == 0);
}

/* ---- The threads ------------------------------------------------------------------------------ */

static int until(const char *id, const char *what, float v)
{
    for (int i = 0; i < 400; i++) {
        player_lock();
        const float x = what ? get(id, what) : (float)on(id);
        player_unlock();
        if (x == v) return 1;
        nap(10);
    }
    return 0;
}
static int names(const char *want) { char s[200]; for (int i = 0; i < 400; i++) { midi_in_names(s, sizeof s); if (!strcmp(s, want)) return 1; nap(10); } printf("  names: %s\n", s); return 0; }
static int learnt(struct sacl_link *l, int ms) { for (; ms > 0; ms -= 10) { if (midi_in_learnt(l)) return 1; nap(10); } return 0; }

static void *sound(void *stop)
{
    static float x[512];
    while (!__extension__ ({ pthread_mutex_lock(&lock); int s = *(int *)stop; pthread_mutex_unlock(&lock); s; })) { sacl_board_process(B, x, 256); nap(2); }
    return 0;
}

static void threads(void)
{
    struct sacl_link l;
    int stop = 0;
    pthread_t t;
    if (open_text(BOARD("{\"control\":7,\"pedal\":\"eq\",\"set\":\"eq.hz125\"},{\"note\":50,\"pedal\":\"b\"}"))) { bad++; return; }
    pthread_create(&t, 0, sound, &stop);
    midi_in_start(B);
    check("it finds the device", names("Keys"));
    nap(50);
    for (int i = 0; i <= 127; i++) PLAY(0xB4, 7, (uint8_t)i);
    check("a knob turned on the device turns the board's", until("eq", "eq.hz125", 15));
    PLAY(0x90, 50, 99);
    check("a key switches the pedal", until("b", 0, 0));
    midi_in_learn(1);
    PLAY(0xF8, 0xF0, 1, 2, 0xF7, 0x80, 50, 0, 0xB4, 7, 3, 0xB4, 7, 0);
    check("one is learnt: not a clock, nor a key let go", learnt(&l, 3000) && l.from == SACL_LINK_CONTROL && l.number == 7 && l.channel == 5);
    check("the next is for the board again", until("eq", "eq.hz125", -15));
    midi_in_learn(1);
    PLAY(0xB4, 7, 127);
    check("the same knob, still turning, is not learnt again", !learnt(&l, 200) && until("eq", "eq.hz125", 15));
    PLAY(0x91, 12, 1);
    check("but another key is", learnt(&l, 3000) && l.from == SACL_LINK_NOTE && l.number == 12 && l.channel == 2);
    pthread_mutex_lock(&lock); present = 0; pthread_mutex_unlock(&lock);
    check("pulled out", names(""));
    pthread_mutex_lock(&lock); present = 3; pthread_mutex_unlock(&lock);
    check("and put in again", names("Keys"));
    nap(300);
    PLAY(0xB4, 7, 0);
    check("it goes on", until("eq", "eq.hz125", -15));
    midi_in_end();
    pthread_mutex_lock(&lock); stop = 1; pthread_mutex_unlock(&lock);
    pthread_join(t, 0);
}

int main(int argc, char **argv)
{
    static const struct sacl_board_to to = { 0, say, 0 };
    struct sacl_midi_device d[4];
    if (argc < 3) return 2;
#ifndef __LeptOS__
    check("no MIDI on this system", sacl_midi_list(d, 4) == 0);
#endif
    (void)d;
    packets();
    device();
    struct sacl_shelf *shelf = sacl_shelf_new(argv[1], strcmp(argv[2], "-") ? argv[2] : 0);
    if (getenv("SACL_CELL")) sacl_shelf_cells(shelf, getenv("SACL_CELL"));
    B = sacl_board_new(shelf, 48000, 2, &to);
    links();
    threads();
    sacl_board_free(B);
    sacl_shelf_free(shelf);
    printf("%d failed\n", bad);
    return bad != 0;
}
