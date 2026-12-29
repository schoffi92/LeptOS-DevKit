/* SPDX-License-Identifier: GPL-2.0-only
 *
 * fxrun.c - run one SACL effect on a WAV file:
 *
 *   fxrun effect.so                      its parameters
 *   fxrun effect.so in.wav out.wav [SECONDS:NAME=VALUE]...
 *
 *   fxrun looper.so in.wav out.wav 0:slot1=Recording 2:slot1=Active
 *   fxrun looper.so in.wav out.wav 0:file1=drums.wav 0:slot1=Active 3:save2=mine.wav
 *
 * What an effect sends to a file (Forward) is written there, never over
 * another. What it sends to a channel of its own goes to audiod with
 * "--live" before the rest (on LeptOS): then it takes as long as the sound
 * does. "--send FILE" writes what it sends anywhere to FILE.
 *
 * An effect with two inputs takes the second from "--in2 FILE", and the
 * second output goes to "--out2 FILE".
 *
 * VALUE is a number or a choice's name. 16-bit WAV, mono or stereo. It ends
 * with 3 if the effect had to be muted, or is too slow to be used live.
 */
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "sacl_effect.h"
#include "guard.h"
#include "wav.h"
#include "record.h"
#ifdef __LeptOS__
#include "out.h"
#endif

#define BLOCK 256

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

struct event { double at; uint32_t param; float value; char *file, *text; };

static void die(const char *what, const char *which)
{
    fprintf(stderr, "fxrun: %s%s%s\n", what, which ? ": " : "", which ? which : "");
    exit(1);
}
static uint32_t u32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static int parse(const struct sacl_effect *fx, char *s, struct event *e)
{
    char *end, *name, *value;
    e->at = strtod(s, &end);
    if (end == s || *end != ':' || !(e->at >= 0)) return 0;
    name = end + 1;
    if (!(value = strchr(name, '='))) return 0;
    *value++ = 0;
    for (e->param = 0; e->param < fx->param_count; e->param++) {
        const struct sacl_param *p = &fx->params[e->param];
        if (strcmp(p->id, name)) continue;
        if (p->flags & (SACL_FILE | SACL_SAVE | SACL_TEXT)) { e->file = value; return *value || (p->flags & SACL_TEXT); }
        for (int i = 0; p->choices && i <= (int)(p->max - p->min); i++)
            if (!strcasecmp(p->choices[i], value)) { e->value = p->min + (float)i; return 1; }
        e->value = strtof(value, &end);
        return end != value && !*end;
    }
    return 0;
}

static void save_file(const struct sacl_effect *fx, void *state, uint32_t rate, uint32_t ch, const struct event *e)
{
    float x[BLOCK * 2];
    struct wav_out w;
    uint32_t n, from = 0;
    const char *why;
    if (!(fx->get(state, e->param) > 0)) { fprintf(stderr, "fxrun: %s: nothing to save now\n", e->file); return; }
    if ((why = wav_begin(&w, e->file, rate, ch))) die(e->file, why);
    while ((n = fx->files->save(state, e->param, from, x, BLOCK)) && n != SACL_CHANGED) {
        if ((why = wav_more(&w, x, n))) { wav_end(&w, 0); die(e->file, why); }
        from += n;
    }
    if ((why = wav_end(&w, n != SACL_CHANGED))) die(e->file, why);
}

/* As SACL would, but that here nothing plays meanwhile. */
static void put_file(const struct sacl_effect *fx, void *state, uint32_t rate, uint32_t ch, const struct event *e)
{
    const struct sacl_param *p = &fx->params[e->param];
    struct wav w;
    const char *why = wav_read(e->file, rate, ch, (uint32_t)(p->max * (float)rate), &w);
    if (why) die(e->file, why);
    if (w.cut) fprintf(stderr, "fxrun: %s: only its first %g s\n", e->file, p->max);
    void *s = fx->files->load(state, e->param, w.frames, w.count);
    free(w.frames);
    if (!s) die(e->file, "not enough memory");
    if (!fx->files->install(state, e->param, s)) {
        fx->files->unload(s);
        fprintf(stderr, "fxrun: %s: not taken: the effect is busy\n", e->file);
    }
}

static int by_time(const void *a, const void *b)
{
    const struct event *x = a, *y = b;
    if (x->at != y->at) return x->at < y->at ? -1 : 1;
    return x < y ? -1 : 1;
}

static void end_file(struct sacl_record *r)
{
    char path[SACL_RECORD_PATH];
    if (!r->open) return;
    strcpy(path, r->path);
    const char *why = sacl_record_end(r);
    if (why) die(path, why);
    fprintf(stderr, "fxrun: wrote %s\n", path);
}

int main(int argc, char **argv)
{
    const char *send = 0, *in2 = 0, *out2 = 0;
    int live = 0;
    for (; argc > 2 && !strncmp(argv[1], "--", 2); argc--, argv++) {
        if (!strcmp(argv[1], "--send")) { send = argv[2]; argc--; argv++; }
        else if (!strcmp(argv[1], "--in2")) { in2 = argv[2]; argc--; argv++; }
        else if (!strcmp(argv[1], "--out2")) { out2 = argv[2]; argc--; argv++; }
#ifdef __LeptOS__
        else if (!strcmp(argv[1], "--live")) live = 1;
#endif
        else die("no such option", argv[1]);
    }
    if (argc != 2 && argc < 4) die("fxrun effect.so [in.wav out.wav [SECONDS:NAME=VALUE]...]", 0);
    void *lib = dlopen(argv[1], RTLD_NOW);
    if (!lib) die(argv[1], dlerror());
    const struct sacl_effect *(*entry)(void);
    *(void **)&entry = dlsym(lib, "sacl_effect_entry");
    const struct sacl_effect *fx = entry ? entry() : 0;
    if (!fx || fx->api != SACL_EFFECT_API) die(argv[1], "not an effect for this SACL");

    if ((!fx->process && !(fx->ports && fx->ports->process)) || !fx->create || !fx->set || !fx->get || !fx->destroy) die(argv[1], "an effect with parts missing");
    if (fx->ports && (fx->ports->ins > 2 || fx->ports->outs > 2)) die(argv[1], "fxrun has two inputs and outputs at most");
    if (in2 && !(fx->ports && fx->ports->ins > 1)) die(argv[1], "it has one input");
    if (out2 && !(fx->ports && fx->ports->outs > 1)) die(argv[1], "it has one output");

    if (argc == 2) {
        printf("%s (%s)\n", fx->name, fx->id);
        for (uint32_t i = 0; i < fx->param_count; i++) {
            const struct sacl_param *p = &fx->params[i];
            printf("  %-10s %-14s %g..%g, %g at first %s%s\n", p->id, p->name, p->min, p->max, p->def,
                   p->unit, p->flags & SACL_OUTPUT ? "(shown)" : p->flags & SACL_TRIGGER ? "(button)" : p->flags & SACL_FILE ? "(a WAV file)" : p->flags & SACL_SAVE ? "(to a WAV file)" : p->flags & SACL_TEXT ? "(words)" : "");
        }
        return 0;
    }

    FILE *f = fopen(argv[2], "rb");
    if (!f) die("cannot open", argv[2]);
    unsigned char h[44], c[8], fmt[16] = { 0 };
    uint32_t bytes = 0, rate, ch;
    if (fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) die("not a WAV file", argv[2]);
    for (;;) {
        if (fread(c, 1, 8, f) != 8) die("no sound in", argv[2]);
        bytes = u32(c + 4);
        if (!memcmp(c, "data", 4)) break;
        long skip = (long)bytes + (bytes & 1);
        if (!memcmp(c, "fmt ", 4) && bytes >= 16) { if (fread(fmt, 1, 16, f) != 16) die("cut short", argv[2]); skip -= 16; }
        if (fseek(f, skip, SEEK_CUR)) die("cut short", argv[2]);
    }
    ch = fmt[2]; rate = u32(fmt + 4);
    if (fmt[3] || ch < 1 || ch > 2 || fmt[14] != 16) die("not 16-bit mono or stereo", argv[2]);

    int events = argc - 4, next = 0;
    struct event *ev = calloc((size_t)events + 1, sizeof *ev);
    if (!ev) die("not enough memory", 0);
    for (int i = 0; i < events; i++) {
        char *copy = strdup(argv[4 + i]);
        if (!copy || !parse(fx, copy, &ev[i])) die("not SECONDS:NAME=VALUE for this effect", argv[4 + i]);
        ev[i].text = copy;
    }
    qsort(ev, (size_t)events, sizeof *ev, by_time);

    void *state = fx->create(rate, ch);
    if (!state) die("the effect does not start", "too little memory, or this rate");
    struct wav_out o;
    const char *why = wav_begin(&o, argv[3], rate, ch);
    if (why) die(argv[3], why);

    struct wav second = { 0 };
    if (in2 && (why = wav_read(in2, rate, ch, 1u << 28, &second))) die(in2, why);
    struct wav_out o2;
    if (out2 && (why = wav_begin(&o2, out2, rate, ch))) die(out2, why);

    struct wav_out sent;
    struct sacl_record rec;
    sacl_record_init(&rec, rate, ch);
    if (send && (why = wav_begin(&sent, send, rate, ch))) die(send, why);
#ifdef __LeptOS__
    struct sacl_out out;
    sacl_out_init(&out, rate, ch);
#endif

    /* All of the input, then silence for as long as the effect still sounds
       (a minute at most, and not for one that never ends). What it is late
       by is cut from the start. */
    uint64_t first = bytes / (2 * ch), done = 0, late = 0;
    uint64_t total = first > second.count ? first : second.count;
    uint32_t blocks = 0, slow = 0;
    enum sacl_fault fault = SACL_FINE;
    int16_t pcm[BLOCK * 2];
    float x[BLOCK * 2], x2[BLOCK * 2], y[BLOCK * 2];
    float *const sound[2] = { x, x2 };
    for (;;) {
        uint64_t n = BLOCK;
        /* Changes happen on their exact frame. */
        for (; next < events; next++) {
            uint64_t at = (uint64_t)(ev[next].at * rate + 0.5);
            if (at > done) { if (at - done < n) n = at - done; break; }
            if (fx->params[ev[next].param].flags & SACL_SAVE) save_file(fx, state, rate, ch, &ev[next]);
            else if (fx->params[ev[next].param].flags & SACL_TEXT) fx->text->set(state, ev[next].param, ev[next].file);
            else if (ev[next].file) put_file(fx, state, rate, ch, &ev[next]);
            else fx->set(state, ev[next].param, ev[next].value);
        }
        if (!done && fx->latency) late = fx->latency(state);
        if (done < total) {
            if (n > total - done) n = total - done;
            uint64_t want = done >= first ? 0 : first - done < n ? first - done : n;
            size_t got = want ? fread(pcm, 2 * ch, (size_t)want, f) : 0;
            if (got < want) {                           /* the file is cut short */
                first = done + got;
                total = first > second.count ? first : second.count;
                if (n > total - done) n = total - done;
                if (!n) continue;
            }
            memset(x, 0, sizeof x);
            for (uint32_t i = 0; i < got * ch; i++) x[i] = (float)pcm[i] / 32767;
        } else {
            uint32_t tail = fx->tail ? fx->tail(state) : 0;
            if (done < total + late) { if (n > total + late - done) n = total + late - done; }
            else if (!tail || tail == SACL_FOREVER || done >= total + late + 60 * (uint64_t)rate) break;
            memset(x, 0, sizeof x);
        }
        memset(x2, 0, sizeof x2);
        if (done < second.count)
            memcpy(x2, second.frames + done * ch, (size_t)(second.count - done < n ? second.count - done : n) * ch * sizeof(float));
        double start = now();
        if (fx->ports) fx->ports->process(state, sound, (uint32_t)n);
        else fx->process(state, x, (uint32_t)n);
        if (n == BLOCK) { blocks++; slow += now() - start > (double)n / rate; }
        for (void *old; fx->files && (old = fx->files->collect(state));) fx->files->unload(old);
        while (fx->send) {
            const char *name = fx->send->name(state), *file = fx->send->file(state);
            if (!file) end_file(&rec);
            uint32_t got = fx->send->take(state, y, BLOCK);
            if (!got) break;
            if (file && (why = sacl_record_put(&rec, file, y, got))) die(file, why);
            if (send && (why = wav_more(&sent, y, got))) { wav_end(&sent, 0); die(send, why); }
#ifdef __LeptOS__
            if (live && name) sacl_out_put(&out, name, y, got, 1);
#endif
            (void)name;
        }
        sacl_guard(&fault, x, (uint32_t)n * ch);
        uint64_t skip = done >= late ? 0 : late - done < n ? late - done : n;
        if ((why = wav_more(&o, x + skip * ch, (uint32_t)(n - skip)))) { wav_end(&o, 0); die(argv[3], why); }
        if (out2) {
            sacl_guard(&fault, x2, (uint32_t)n * ch);
            if ((why = wav_more(&o2, x2 + skip * ch, (uint32_t)(n - skip)))) { wav_end(&o2, 0); die(out2, why); }
        }
        done += n;
    }
    for (uint32_t i = 0; i < fx->param_count; i++)
        if (fx->params[i].flags & SACL_OUTPUT) {
            const struct sacl_param *p = &fx->params[i];
            float v = fx->get(state, i);
            if (p->choices) printf("%s=%s\n", p->id, p->choices[(int)(v - p->min)]);
            else printf("%s=%g\n", p->id, v);
        }
    for (int i = 0; i < events; i++) free(ev[i].text);
    free(ev);
    fx->destroy(state);

    if ((why = wav_end(&o, 1))) die(argv[3], why);
    if (out2 && (why = wav_end(&o2, 1))) die(out2, why);
    free(second.frames);
    end_file(&rec);
    if (send && (why = wav_end(&sent, 1))) die(send, why);
#ifdef __LeptOS__
    if (live && out.lost) fprintf(stderr, "fxrun: %llu frames did not get to audiod\n", (unsigned long long)out.lost);
    sacl_out_close(&out, 5000);
#endif
    (void)live;
    if (fault != SACL_FINE) fprintf(stderr, "fxrun: muted: %s\n", sacl_fault_name(fault));
    /* One late block may be the computer's doing. */
    if (slow > blocks / 10) fprintf(stderr, "fxrun: too slow: %u of %u blocks took longer than they last\n", slow, blocks);
    return fault != SACL_FINE || slow > blocks / 10 ? 3 : 0;
}
