/* SPDX-License-Identifier: LGPL-2.1-only
 * cell.c - see cell.h.
 *
 * Every answer brings all values, so get() asks nobody. A thread looks 50
 * times a second at the calls that wait. It counts how often it saw the same
 * one, and does not look at the clock: when the whole computer stood still,
 * no effect is to blame.
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "atom.h"
#include "cell.h"
#include "wire.h"

#define TICK    20              /* ms */
#define SOON    10              /* ticks: while sound may wait for it */
#define LONG    500             /* to start, or to take a sound file */
#define VALUES  256
#define CHOICES 256

struct kind {
    struct sacl_effect fx;      /* the first: a kind is found by it */
    char *program, *library, *words;
    struct sacl_param *params;
    const char **choices;
};

struct cell {
    struct cell *next;
    const struct kind *kind;
    struct wire wire;
    pthread_mutex_t talk;       /* one call at a time */
    atom_uint call, limit;      /* the number of the one that waits, and how long it may; 0: none */
    unsigned seen, ticks;       /* the watching thread's */
    atom_int fault;
    uint32_t channels, latency, tail, sent;
    atom_float value[VALUES];
    char *text[VALUES];         /* as last asked for */
    char name[64], file[512];
    float sound[CELL_FRAMES * 2];
    /* (TinyCC knows no _Alignas) */
    char out[WIRE_MOST] __attribute__((aligned(8))), in[WIRE_MOST] __attribute__((aligned(8)));
};

/* ---- The thread that watches ------------------------------------------------ */

static pthread_mutex_t all_lock = PTHREAD_MUTEX_INITIALIZER;
static struct cell *all;

static void *watch(void *unused)
{
    for (;;) {
        nanosleep(&(struct timespec){ 0, TICK * 1000000 }, 0);
        pthread_mutex_lock(&all_lock);
        for (struct cell *c = all; c; c = c->next) {
            const unsigned limit = c->limit, call = c->call;
            if (!limit || call != c->seen) { c->seen = call; c->ticks = 0; continue; }
            if (++c->ticks < limit || c->fault) continue;
            c->fault = SACL_STUCK;
            wire_kill(&c->wire);
        }
        pthread_mutex_unlock(&all_lock);
    }
    return unused;
}

static int watched(struct cell *c)
{
    static int runs;
    pthread_mutex_lock(&all_lock);
    if (!runs) {
        pthread_t t;
        pthread_attr_t a;
        pthread_attr_init(&a);
        pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
        pthread_attr_setstacksize(&a, 64 * 1024);
        runs = !pthread_create(&t, &a, watch, 0);
        pthread_attr_destroy(&a);
    }
    if (runs) { c->next = all; all = c; }
    pthread_mutex_unlock(&all_lock);
    return runs;
}

static void drop(struct cell *c)
{
    pthread_mutex_lock(&all_lock);
    for (struct cell **at = &all; *at; at = &(*at)->next) if (*at == c) { *at = c->next; break; }
    pthread_mutex_unlock(&all_lock);
    wire_close(&c->wire);
    for (int i = 0; i < VALUES; i++) free(c->text[i]);
    pthread_mutex_destroy(&c->talk);
    free(c);
}

/* ---- Calls ---------------------------------------------------------------------- */

/* The call is in c->out, `more` bytes after its head. What the answer brings
   is at *got, *size bytes. Its result; 0 if there is none, and then the cell
   is at fault. With c->talk. */
static uint32_t ask(struct cell *c, struct cell_call head, uint32_t more, unsigned limit, const char **got, uint32_t *size)
{
    struct cell_answer a;
    const uint32_t values = c->kind ? c->kind->fx.param_count : 0;
    *size = 0;
    if (c->fault) return 0;
    memcpy(c->out, &head, sizeof head);
    c->call++;
    c->limit = limit;
    const int n = wire_call(&c->wire, c->out, (uint32_t)sizeof head + more, c->in, sizeof c->in);
    c->limit = 0;
    if (n >= (int)sizeof a) memcpy(&a, c->in, sizeof a);
    const size_t start = sizeof a + (n >= (int)sizeof a && a.values <= VALUES ? a.values : 0) * sizeof(float);
    if (n < (int)sizeof a || (size_t)n < start || (a.values && a.values != values)) {
        int fine = SACL_FINE;
        atom_change(&c->fault, &fine, SACL_CRASHED);
        return 0;
    }
    for (uint32_t i = 0; i < a.values; i++) { float v; memcpy(&v, c->in + sizeof a + i * sizeof v, sizeof v); c->value[i] = v; }
    c->latency = a.latency;
    c->tail = a.tail;
    *got = c->in + start;
    *size = (uint32_t)n - (uint32_t)start;
    return a.result;
}

static uint32_t simple(struct cell *c, struct cell_call head, unsigned limit)
{
    const char *got;
    uint32_t size;
    pthread_mutex_lock(&c->talk);
    uint32_t r = ask(c, head, 0, limit, &got, &size);
    pthread_mutex_unlock(&c->talk);
    return r;
}

/* The answer was not what it must be. */
static void nonsense(struct cell *c)
{
    int fine = SACL_FINE;
    atom_change(&c->fault, &fine, SACL_CRASHED);
}

static struct cell *start(const char *program, const char *library, const char *id, const struct kind *kind)
{
    char *argv[] = { "sacl-cell", (char *)library, (char *)id, 0 };
    struct cell *c = calloc(1, sizeof *c);
    if (!c) return 0;
    c->kind = kind;
    pthread_mutex_init(&c->talk, 0);
    if (wire_open(&c->wire, program, argv) || !watched(c)) { drop(c); return 0; }
    return c;
}

/* ---- The effect's functions -------------------------------------------------------- */

static void cell_destroy(void *fx) { drop(fx); }
static float cell_get(void *fx, uint32_t param) { return param < VALUES ? ((struct cell *)fx)->value[param] : 0; }
static uint32_t cell_latency(void *fx) { return ((struct cell *)fx)->latency; }
static uint32_t cell_tail(void *fx) { struct cell *c = fx; return c->fault ? 0 : c->tail; }
static void cell_set(void *fx, uint32_t param, float v) { simple(fx, (struct cell_call){ CELL_SET, param, 0, 0, v }, SOON); }

static void through(struct cell *c, float *const *sound, uint32_t ins, uint32_t outs, uint32_t count)
{
    const char *got;
    uint32_t size, head = sizeof(struct cell_call);
    for (uint32_t at = 0, n; at < count; at += n) {
        n = count - at < CELL_FRAMES ? count - at : CELL_FRAMES;
        const uint32_t bytes = n * c->channels * (uint32_t)sizeof(float);
        pthread_mutex_lock(&c->talk);
        for (uint32_t i = 0; i < ins; i++) memcpy(c->out + head + i * bytes, sound[i] + at * c->channels, bytes);
        ask(c, (struct cell_call){ CELL_PROCESS, 0, n, 0, 0 }, ins * bytes, SOON, &got, &size);
        if (!c->fault && size != outs * bytes) nonsense(c);
        for (uint32_t i = 0; i < outs; i++) {
            if (c->fault) memset(sound[i] + at * c->channels, 0, bytes);
            else memcpy(sound[i] + at * c->channels, got + i * bytes, bytes);
        }
        pthread_mutex_unlock(&c->talk);
    }
}

static void cell_process(void *fx, float *frames, uint32_t count) { through(fx, &frames, 1, 1, count); }

static void cell_ports(void *fx, float *const *sound, uint32_t count)
{
    const struct sacl_ports *p = ((struct cell *)fx)->kind->fx.ports;
    through(fx, sound, p->ins, p->outs, count);
}

static const char *keep_words(struct cell *c, uint32_t param, const char *got, uint32_t size)
{
    if (!c->fault && size && !got[size - 1]) { free(c->text[param]); c->text[param] = strdup(got); }
    return c->text[param];
}

static void cell_text_set(void *fx, uint32_t param, const char *words)
{
    struct cell *c = fx;
    const char *got = 0;
    uint32_t size = (uint32_t)strlen(words) + 1;
    if (param >= VALUES) return;
    if (size > 8192) size = 8192;
    pthread_mutex_lock(&c->talk);
    memcpy(c->out + sizeof(struct cell_call), words, size);
    c->out[sizeof(struct cell_call) + size - 1] = 0;
    ask(c, (struct cell_call){ CELL_TEXT, param, 0, 0, 0 }, size, SOON, &got, &size);
    keep_words(c, param, got, size);
    pthread_mutex_unlock(&c->talk);
}

static const char *cell_text_get(void *fx, uint32_t param)
{
    struct cell *c = fx;
    const char *got = 0;
    uint32_t size;
    if (param >= VALUES) return 0;
    if (c->text[param] || c->fault) return c->text[param];
    pthread_mutex_lock(&c->talk);
    ask(c, (struct cell_call){ CELL_WORDS, param, 0, 0, 0 }, 0, SOON, &got, &size);
    keep_words(c, param, got, size);
    pthread_mutex_unlock(&c->talk);
    return c->text[param];
}

/* name() asks for all three; board.c calls file() and take() after it. */
static const char *cell_send_name(void *fx)
{
    struct cell *c = fx;
    const char *got, *file;
    uint32_t size;
    c->name[0] = c->file[0] = 0;
    pthread_mutex_lock(&c->talk);
    c->sent = ask(c, (struct cell_call){ CELL_SEND, 0, CELL_FRAMES, 0, 0 }, 0, SOON, &got, &size);
    const uint32_t bytes = c->sent <= CELL_FRAMES ? c->sent * c->channels * (uint32_t)sizeof(float) : UINT32_MAX;
    if (c->fault) c->sent = 0;
    else if (bytes > size || size - bytes < 2 || got[size - bytes - 1] || !(file = memchr(got, 0, size - bytes)) || ++file == got + size - bytes) { nonsense(c); c->sent = 0; }
    else {
        snprintf(c->name, sizeof c->name, "%s", got);
        snprintf(c->file, sizeof c->file, "%s", file);
        memcpy(c->sound, got + size - bytes, bytes);
    }
    pthread_mutex_unlock(&c->talk);
    return c->name[0] ? c->name : 0;
}
static const char *cell_send_file(void *fx) { struct cell *c = fx; return c->file[0] ? c->file : 0; }
static uint32_t cell_send_take(void *fx, float *frames, uint32_t count)
{
    struct cell *c = fx;
    const uint32_t n = c->sent < count ? c->sent : count;
    memcpy(frames, c->sound, (size_t)n * c->channels * sizeof *frames);
    c->sent = 0;
    return n;
}

/* A sound file goes there in pieces. What load() makes stays there: here it
   is the cell itself. */
static void *cell_load(void *fx, uint32_t param, const float *frames, uint32_t count)
{
    struct cell *c = fx;
    const char *got;
    uint32_t size, good = simple(c, (struct cell_call){ CELL_LOAD, param, count, 0, 0 }, LONG);
    for (uint32_t at = 0, n; good && at < count; at += n) {
        n = count - at < 4 * CELL_FRAMES ? count - at : 4 * CELL_FRAMES;
        const uint32_t bytes = n * c->channels * (uint32_t)sizeof(float);
        pthread_mutex_lock(&c->talk);
        memcpy(c->out + sizeof(struct cell_call), frames + (size_t)at * c->channels, bytes);
        good = ask(c, (struct cell_call){ CELL_LOAD_MORE, param, n, at, 0 }, bytes, SOON, &got, &size);
        pthread_mutex_unlock(&c->talk);
    }
    good = good && simple(c, (struct cell_call){ CELL_LOAD_MAKE, param, count, 0, 0 }, SOON);
    for (int i = 0; good; i++) {        /* 1: not yet, 2: made */
        good = simple(c, (struct cell_call){ CELL_LOAD_READY, 0, 0, 0, 0 }, SOON);
        if (good != 1) break;
        if (i == LONG * TICK / 5) {
            int fine = SACL_FINE;
            if (atom_change(&c->fault, &fine, SACL_STUCK)) wire_kill(&c->wire);
            return 0;
        }
        nanosleep(&(struct timespec){ 0, 5000000 }, 0);
    }
    return good ? c : 0;
}
static int cell_install(void *fx, uint32_t param, void *loaded) { (void)loaded; return (int)simple(fx, (struct cell_call){ CELL_INSTALL, param, 0, 0, 0 }, SOON); }
static void *cell_collect(void *fx) { (void)fx; return 0; }     /* (the process does so itself) */
static void cell_unload(void *loaded) { simple(loaded, (struct cell_call){ CELL_UNLOAD, 0, 0, 0, 0 }, SOON); }

static uint32_t cell_save(void *fx, uint32_t param, uint32_t from, float *frames, uint32_t count)
{
    struct cell *c = fx;
    const char *got;
    uint32_t size;
    pthread_mutex_lock(&c->talk);
    uint32_t n = ask(c, (struct cell_call){ CELL_SAVE, param, count < CELL_FRAMES ? count : CELL_FRAMES, from, 0 }, 0, SOON, &got, &size);
    if (c->fault) n = SACL_CHANGED;
    else if (n != SACL_CHANGED) {
        if (n > count || n > CELL_FRAMES || size != n * c->channels * sizeof *frames) { nonsense(c); n = SACL_CHANGED; }
        else memcpy(frames, got, size);
    }
    pthread_mutex_unlock(&c->talk);
    return n;
}

enum sacl_fault sacl_cell_fault(const void *fx) { return (enum sacl_fault)((const struct cell *)fx)->fault; }

void *sacl_cell_new(const struct sacl_effect *fx, uint32_t rate, uint32_t channels)
{
    const struct kind *k = (const struct kind *)fx;
    struct cell *c = start(k->program, k->library, k->fx.id, k);
    if (!c) return 0;
    c->channels = channels;
    if (!simple(c, (struct cell_call){ CELL_START, channels, rate, 0, 0 }, LONG)) { drop(c); return 0; }
    return c;
}

/* ---- What it is ------------------------------------------------------------------------ */

static const char *next_words(const char **at, const char *end)
{
    const char *s = *at, *zero = s < end ? memchr(s, 0, (size_t)(end - s)) : 0;
    *at = zero ? zero + 1 : end;
    return zero ? s : 0;
}

/* The words stay in k->words. 0: it is no good. */
static int read_about(struct kind *k, uint32_t size)
{
    static const struct sacl_files files = { cell_load, cell_install, cell_collect, cell_unload, cell_save };
    static const struct sacl_text text = { cell_text_set, cell_text_get };
    static const struct sacl_send send = { cell_send_name, cell_send_file, cell_send_take };
    const char *at = k->words, *end = at + size;
    struct cell_about a;
    uint32_t used = 0;
    if (size < sizeof a) return 0;
    memcpy(&a, at, sizeof a);
    at += sizeof a;
    if (a.params > VALUES || !a.ins || !a.outs || a.ins > SACL_MAX_PORTS || a.outs > SACL_MAX_PORTS) return 0;
    k->params = calloc(a.params + 1, sizeof *k->params);
    k->choices = calloc((size_t)a.params + 4096, sizeof *k->choices);
    struct sacl_ports *ports = calloc(1, sizeof *ports);
    if (!k->params || !k->choices || !ports) { free(ports); return 0; }
    *ports = (struct sacl_ports){ a.ins, a.outs, cell_ports };
    k->fx = (struct sacl_effect){
        .api = a.api, .id = next_words(&at, end), .name = next_words(&at, end), .params = k->params, .param_count = a.params,
        .destroy = cell_destroy, .set = cell_set, .get = cell_get, .latency = cell_latency, .tail = cell_tail,
        .files = a.has & CELL_HAS_FILES ? &files : 0, .text = a.has & CELL_HAS_TEXT ? &text : 0, .send = a.has & CELL_HAS_SEND ? &send : 0,
    };
    if (a.has & CELL_HAS_PORTS) k->fx.ports = ports; else { free(ports); k->fx.process = cell_process; }
    if (!k->fx.id || !k->fx.name) return 0;
    for (uint32_t i = 0; i < a.params; i++) {
        struct sacl_param *p = &k->params[i];
        struct cell_param q;
        if ((size_t)(end - at) < sizeof q) return 0;
        memcpy(&q, at, sizeof q);
        at += sizeof q;
        *p = (struct sacl_param){ .min = q.min, .max = q.max, .def = q.def, .flags = q.flags };
        p->id = next_words(&at, end);
        p->name = next_words(&at, end);
        p->unit = next_words(&at, end);
        if (!p->id || !p->name || !p->unit || !(p->min <= p->max)) return 0;
        if ((p->flags & SACL_TEXT && !k->fx.text) || (p->flags & (SACL_FILE | SACL_SAVE) && !k->fx.files)) return 0;
        if (!q.choices) continue;
        if (q.choices > CHOICES || used + q.choices > 4096 || !(p->max - p->min + 1 <= (float)q.choices)) return 0;
        p->choices = k->choices + used;
        for (uint32_t c = 0; c < q.choices; c++) if (!(k->choices[used++] = next_words(&at, end))) return 0;
    }
    return 1;
}

const struct sacl_effect *sacl_cell_about(const char *program, const char *library, const char *id, const char **why)
{
    const char *got;
    uint32_t size = 0, good = 0;
    struct kind *k = calloc(1, sizeof *k);
    struct cell *c = start(program, library, id, 0);
    *why = "an effect cannot get a process of its own";
    if (!k || !c) { free(k); if (c) drop(c); return 0; }
    pthread_mutex_lock(&c->talk);
    good = ask(c, (struct cell_call){ CELL_ABOUT, 0, 0, 0, 0 }, 0, LONG, &got, &size);
    k->program = strdup(program);
    k->library = strdup(library);
    k->words = malloc(size + 1);
    if (good && k->words) memcpy(k->words, got, size);
    pthread_mutex_unlock(&c->talk);
    *why = good ? "an effect's library is no good" : c->fault == SACL_STUCK ? "an effect gets stuck when it is loaded" : "an effect's library does not load";
    good = good && k->program && k->library && k->words && read_about(k, size) && k->fx.api == SACL_EFFECT_API && !strcmp(k->fx.id, id);
    drop(c);
    if (!good) { sacl_cell_forget(&k->fx); return 0; }
    *why = 0;
    return &k->fx;
}

void sacl_cell_forget(const struct sacl_effect *fx)
{
    struct kind *k = (struct kind *)fx;
    if (!k) return;
    free((void *)k->fx.ports);
    free(k->params);
    free(k->choices);
    free(k->words);
    free(k->library);
    free(k->program);
    free(k);
}
