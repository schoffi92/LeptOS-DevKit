/* SPDX-License-Identifier: GPL-2.0-only
 *
 * boardrun.c - run a pedalboard on a WAV file:
 *
 *   boardrun PEDALS board.saclboard in.wav out.wav [SECONDS:CHANGE]...
 *
 * PEDALS is the folder with the .saclpedal files. A CHANGE is
 *
 *   eq.eq.hz4k=6         a setting: the pedal on the board, the effect in it,
 *                        its parameter
 *   looper.looper.save1>loop.wav     save a sound
 *   eq=off  eq=on        switch a pedal
 *   eq@0                 move it: 0 is the first place
 *   -eq                  take it away
 *   +equalizer@2         add one of these
 *   mix#2<eq             a cable to its second input
 *
 * Before the files: "--save FILE" writes the board as it is at the end;
 * "--show" says how it went; "--live" (on LeptOS) lets channels of their own
 * be heard, and takes as long as the sound does; "--cache FOLDER" is where
 * the effects' libraries go, ~/.cache/sacl if it is not given.
 * "--cells PROGRAM" runs each effect in a process of its own: the path of
 * sacl-cell.
 *
 * It ends with 3 if a pedal had to be muted.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "board.h"
#include "pack.h"
#include "wav.h"
#ifdef __LeptOS__
#include "out.h"
#endif

#define BLOCK 256

static void die(const char *what, const char *why)
{
    fprintf(stderr, "boardrun: %s%s%s\n", what, why ? ": " : "", why ? why : "");
    exit(1);
}

static void say(void *user, const char *words) { (void)user; fprintf(stderr, "boardrun: %s\n", words); }

#ifdef __LeptOS__
static struct { char id[SACL_ID]; struct sacl_out out; } out[SACL_BOARD_MOST];
static uint32_t rate_, channels_;
static void channel(void *user, const char *id, const char *name, const float *frames, uint32_t count)
{
    int i = 0;
    (void)user;
    while (i < SACL_BOARD_MOST - 1 && out[i].id[0] && strcmp(out[i].id, id)) i++;
    if (!out[i].id[0]) {
        snprintf(out[i].id, sizeof out[i].id, "%s", id);
        sacl_out_init(&out[i].out, rate_, channels_);
    }
    if (count) sacl_out_put(&out[i].out, name, frames, count, 1); else sacl_out_close(&out[i].out, 2000);
}
#endif

struct change { double at; char *what; };
static int by_time(const void *a, const void *b)
{
    const struct change *x = a, *y = b;
    if (x->at != y->at) return x->at < y->at ? -1 : 1;
    return x->what < y->what ? -1 : 1;
}

static const char *change(struct sacl_board *b, char *s)
{
    char *p;
    if (*s == '-') return sacl_board_remove(b, s + 1);
    if (*s == '+') {
        uint32_t at = SACL_BOARD_MOST;
        if ((p = strchr(s, '@'))) { *p = 0; at = (uint32_t)strtoul(p + 1, 0, 10); }
        return sacl_board_add(b, s + 1, 0, at);
    }
    size_t id = strcspn(s, ".=@#");
    char kind = s[id];
    if (!kind) return "not a change";
    s[id] = 0;
    char *rest = s + id + 1;
    if (kind == '@') return sacl_board_move(b, s, (uint32_t)strtoul(rest, 0, 10));
    if (kind == '=') return !strcmp(rest, "on") ? sacl_board_switch(b, s, 1) : !strcmp(rest, "off") ? sacl_board_switch(b, s, 0) : "on or off";
    if (kind == '#') {
        uint32_t in = (uint32_t)strtoul(rest, &p, 10);
        return *p != '<' || !in ? "not a change" : sacl_board_cable(b, s, in - 1, p[1] ? p + 1 : 0);
    }
    p = rest + strcspn(rest, "=>");
    if (!*p) return "not a change";
    kind = *p;
    *p = 0;
    return kind == '=' ? sacl_board_set(b, s, rest, p + 1) : sacl_board_save(b, s, rest, p + 1);
}

static const char *own_cache(void)
{
    static char p[512];
    const char *home = getenv("HOME");
    if (!home || strlen(home) > sizeof p - 32) die("no home folder", 0);
    snprintf(p, sizeof p, "%s/.cache", home);
    mkdir(p, 0700);
    strcat(p, "/sacl");
    if (mkdir(p, 0700) != 0 && errno != EEXIST) die(p, strerror(errno));
    return p;
}

int main(int argc, char **argv)
{
    const char *save = 0, *cache = 0, *cells = 0, *why;
    int show = 0, live = 0, linked = 0;
    for (; argc > 1 && !strncmp(argv[1], "--", 2); argc--, argv++) {
        if (!strcmp(argv[1], "--show")) show = 1;
        else if (!strcmp(argv[1], "--linked")) linked = 1;      /* for the simulator */
        else if (!strcmp(argv[1], "--save") && argc > 2) { save = argv[2]; argc--; argv++; }
        else if (!strcmp(argv[1], "--cells") && argc > 2) { cells = argv[2]; argc--; argv++; }
        else if (!strcmp(argv[1], "--cache") && argc > 2) { cache = argv[2]; argc--; argv++; }
#ifdef __LeptOS__
        else if (!strcmp(argv[1], "--live")) live = 1;
#endif
        else die("no such option", argv[1]);
    }
    if (argc < 5) die("boardrun [--save FILE] [--show] PEDALS board.saclboard in.wav out.wav [SECONDS:CHANGE]...", 0);

    struct wav in;
    if ((why = wav_read(argv[3], 0, 0, 0x0fffffff, &in))) die(argv[3], why);
    const uint32_t rate = in.rate, ch = in.channels;
    struct sacl_shelf *shelf = sacl_shelf_new(argv[1], linked ? 0 : cache ? cache : own_cache());
    if (shelf && cells) sacl_shelf_cells(shelf, cells);
    struct sacl_board_to to = { .say = say };
#ifdef __LeptOS__
    rate_ = rate;
    channels_ = ch;
    if (live) to.channel = channel;
#endif
    struct sacl_board *b = shelf ? sacl_board_new(shelf, rate, ch, &to) : 0;
    if (!b) die("not enough memory", 0);
    size_t size;
    unsigned char *text = file_read(argv[2], 1 << 20, &size, &why);
    if (!text) die(argv[2], why);
    if ((why = sacl_board_open(b, (char *)text, size))) die(argv[2], why);
    free(text);

    int changes = argc - 5, next = 0;
    struct change *c = calloc((size_t)changes + 1, sizeof *c);
    if (!c) die("not enough memory", 0);
    for (int i = 0; i < changes; i++) {
        c[i].at = strtod(argv[5 + i], &c[i].what);
        if (*c[i].what++ != ':' || !(c[i].at >= 0)) die("not SECONDS:CHANGE", argv[5 + i]);
    }
    qsort(c, (size_t)changes, sizeof *c, by_time);

    struct wav_out o;
    if ((why = wav_begin(&o, argv[4], rate, ch))) die(argv[4], why);
    /* All of the sound, then silence for as long as the board still sounds
       (a minute at most, and not if that never ends). What the board is
       late by at first is cut from the start. */
    float x[BLOCK * 2];
    uint64_t done = 0, late = 0;
    for (;;) {
        uint64_t n = BLOCK;
        for (; next < changes; next++) {
            uint64_t at = (uint64_t)(c[next].at * rate + 0.5);
            if (at > done) { if (at - done < n) n = at - done; break; }
            if ((why = change(b, c[next].what))) { wav_end(&o, 0); die(c[next].what, why); }
        }
        if (!done) late = sacl_board_latency(b);
        memset(x, 0, sizeof x);
        if (done < in.count) {
            if (n > in.count - done) n = in.count - done;
            memcpy(x, in.frames + done * ch, (size_t)n * ch * sizeof *x);
        } else if (done < in.count + late) {
            if (n > in.count + late - done) n = in.count + late - done;
        } else {
            uint32_t tail = sacl_board_tail(b);
            if (!tail || tail == SACL_FOREVER || done >= in.count + late + 60 * (uint64_t)rate) break;
        }
        sacl_board_process(b, x, (uint32_t)n);
        sacl_board_tidy(b);
        uint64_t skip = done >= late ? 0 : late - done < n ? late - done : n;
        if ((why = wav_more(&o, x + skip * ch, (uint32_t)(n - skip)))) { wav_end(&o, 0); die(argv[4], why); }
        done += n;
    }
    if ((why = wav_end(&o, 1))) die(argv[4], why);

    int muted = 0;
    struct sacl_board_pedal p;
    for (uint32_t i = 0; sacl_board_look(b, i, &p); i++) {
        if (p.fault != SACL_FINE) { fprintf(stderr, "boardrun: %s was muted: %s\n", p.id, sacl_fault_name(p.fault)); muted = 1; }
        if (show) printf("%-12s %-12s %-7s %5.1f %%\n", p.id, p.name, !p.pedal ? "missing" : p.on ? "on" : "off", (double)p.load * 100);
    }
    if (show) printf("late by %.1f ms\n", 1000.0 * sacl_board_latency(b) / rate);
    if (save) {
        char *s = sacl_board_text(b);
        FILE *f = s ? fopen(save, "wb") : 0;
        if (!f || fputs(s, f) < 0 || fclose(f) != 0) die(save, "cannot write it");
        free(s);
    }
    sacl_board_free(b);
    sacl_shelf_free(shelf);
    free(in.frames);
    free(c);
    (void)live;
    return muted ? 3 : 0;
}
