/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * board.c - see board.h.
 *
 * What runs is a plan: the pedals in their order, with the buffers and the
 * delays between them. A change makes a new plan; the thread with the sound
 * fades out, takes it, and fades in. The old plan, and pedals that are in
 * none any more, are freed by sacl_board_tidy(). `lock` is held for one
 * block of the sound, or for one call into an effect, and never while
 * something waits for memory or the disk.
 */
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "board.h"
#include "cell.h"
#include "links.h"
#include "pack.h"
#include "record.h"
#include "wav.h"

#define BLOCK  256
#define PORTS  SACL_MAX_PORTS
#define FADE   0.005f
#define SLOW   8                /* blocks */
#define MISSING_OUTS PORTS      /* what a pedal that is not there may have */
#define WORDS  300

enum { NOTHING = -1, BOARD = -2 };

struct use {                    /* one effect of one pedal */
    const struct sacl_effect *fx;
    void *state;
    int cell;                   /* it runs in a process of its own */
    float *first;               /* its settings at the start */
    char **file;                /* what was loaded for SACL_FILE */
    enum sacl_fault fault;
    struct sacl_record *record;
    char channel[64];           /* open under this name, or "" */
    char *unsaved;              /* for each SACL_SAVE: recorded since it was last saved? */
    int told;                   /* that its file cannot be written */
};

struct cables {
    uint32_t count;             /* how many it names; others are as usual */
    struct { char from[SACL_ID]; uint32_t out; } in[PORTS];     /* "": nothing */
};

struct unit {                   /* a pedal on the board */
    struct unit *next;          /* on `gone` */
    char id[SACL_ID], name[SACL_ID], version[16];
    const struct sacl_pedal *pedal;     /* 0: missing */
    struct json *settings;      /* a missing one's, as they were */
    int on;
    struct cables c;
    struct use use[SACL_CHAIN];
    float load;
    int slow;
};

struct step {
    struct unit *u;
    int on;
    uint32_t ins, outs, late;           /* late: the pedal alone */
    struct { int from; uint32_t out, wait, at; float *line; } in[PORTS];
    float *port[PORTS];
};

struct plan {
    struct plan *next;          /* on `old` */
    uint32_t count, latency;
    float *memory;
    struct step step[SACL_BOARD_MOST];
};

struct sacl_board {
    struct sacl_shelf *shelf;
    uint32_t rate, channels;
    struct sacl_board_to to;
    char name[WORDS], why[WORDS];

    /* Of the thread that does the rest. */
    struct unit *unit[SACL_BOARD_MOST], *gone;
    uint32_t count;
    struct sacl_link link[SACL_LINKS_MOST];
    struct link_turn turn[SACL_LINKS_MOST];
    uint32_t links;

    pthread_mutex_t lock;       /* for all below, and the effects */
    struct plan *now, *next, *old;
    float gain, step;
    int watch, ran;
    float input[BLOCK * 2];
};

static double seconds(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static const char *because(struct sacl_board *b, const char *a, const char *between, const char *c)
{
    snprintf(b->why, sizeof b->why, "%s%s%s", a, between, c);
    return b->why;
}

static void say(struct sacl_board *b, const char *id, const char *what, const char *why)
{
    char s[WORDS * 2];
    snprintf(s, sizeof s, "%s: %s%s%s", id, what ? what : "", what ? ": " : "", why);
    if (b->to.say) b->to.say(b->to.user, s);
}

/* ---- Pedals -------------------------------------------------------------- */

static void unit_free(struct sacl_board *b, struct unit *u)
{
    if (!u) return;
    for (uint32_t i = 0; u->pedal && i < u->pedal->effects; i++) {
        struct use *s = &u->use[i];
        if (s->record) { sacl_record_end(s->record); free(s->record); }
        if (s->channel[0] && b->to.channel) b->to.channel(b->to.user, u->id, s->channel, 0, 0);
        if (s->state) s->fx->destroy(s->state);
        for (uint32_t k = 0; s->file && k < s->fx->param_count; k++) free(s->file[k]);
        free(s->file);
        free(s->unsaved);
        free(s->first);
    }
    json_free(u->settings);
    free(u);
}

/* A new one with every setting as it is at first. 0: *why. */
static struct unit *unit_new(struct sacl_board *b, const char *id, const char *name, const struct sacl_pedal *pedal, const char **why)
{
    struct unit *u = calloc(1, sizeof *u);
    *why = "not enough memory";
    if (!u) return 0;
    strcpy(u->id, id);
    strcpy(u->name, name);
    u->on = 1;
    u->pedal = pedal;
    if (!pedal) return u;
    strcpy(u->version, pedal->version);
    for (uint32_t i = 0; i < pedal->effects; i++) {
        struct use *s = &u->use[i];
        const struct sacl_effect *fx = s->fx = pedal->chain[i].fx;
        s->cell = pedal->chain[i].cell;
        s->first = calloc(fx->param_count + 1, sizeof *s->first);
        s->file = calloc(fx->param_count + 1, sizeof *s->file);
        s->unsaved = calloc(fx->param_count + 1, 1);
        if (fx->send && !(s->record = calloc(1, sizeof *s->record))) goto no;
        if (s->record) sacl_record_init(s->record, b->rate, b->channels);
        if (!s->first || !s->file || !s->unsaved || !(s->state = s->cell ? sacl_cell_new(fx, b->rate, b->channels) : fx->create(b->rate, b->channels))) goto no;
    }
    /* A knob for several settings has them where it stands at first. */
    const struct json *c = json_get(pedal->doc, "controls");
    for (c = c ? c->child : 0; c; c = c->next) {
        const struct json *sets = json_get(c, "sets"), *start = json_get(c, "start");
        if (!sets || sets->type != JSON_LIST || !start || start->type != JSON_NUMBER) continue;
        for (const struct json *s = sets->child; s; s = s->next) {
            const char *set = json_words(s, "set"), *dot = set ? strchr(set, '.') : 0;
            const struct json *from = json_get(s, "from"), *to = json_get(s, "to");
            if (!dot || !from || !to) continue;
            for (uint32_t i = 0; i < pedal->effects; i++) {
                const struct sacl_effect *fx = pedal->chain[i].fx;
                if (strlen(pedal->chain[i].id) != (size_t)(dot - set) || strncmp(pedal->chain[i].id, set, (size_t)(dot - set))) continue;
                for (uint32_t k = 0; k < fx->param_count; k++)
                    if (!strcmp(fx->params[k].id, dot + 1) && !(fx->params[k].flags & (SACL_TRIGGER | SACL_OUTPUT | SACL_FILE | SACL_SAVE | SACL_TEXT | SACL_LIVE)))
                        fx->set(u->use[i].state, k, (float)(from->number + (to->number - from->number) * start->number));
            }
        }
    }
    for (uint32_t i = 0; i < pedal->effects; i++)
        for (uint32_t k = 0; k < u->use[i].fx->param_count; k++)
            if (!(u->use[i].fx->params[k].flags & SACL_TEXT)) u->use[i].first[k] = u->use[i].fx->get(u->use[i].state, k);
    *why = 0;
    return u;
no:
    unit_free(b, u);
    return 0;
}

static struct unit *find(struct sacl_board *b, const char *id, uint32_t *at)
{
    for (uint32_t i = 0; i < b->count; i++)
        if (!strcmp(b->unit[i]->id, id)) { if (at) *at = i; return b->unit[i]; }
    return 0;
}

/* The effect and parameter of "CHAIN.PARAMETER". */
static struct use *setting(struct unit *u, const char *what, uint32_t *param)
{
    const char *dot = strchr(what, '.');
    for (uint32_t i = 0; dot && u->pedal && i < u->pedal->effects; i++) {
        const char *id = u->pedal->chain[i].id;
        if (strlen(id) != (size_t)(dot - what) || strncmp(id, what, strlen(id))) continue;
        for (*param = 0; *param < u->use[i].fx->param_count; ++*param)
            if (!strcmp(u->use[i].fx->params[*param].id, dot + 1)) return &u->use[i];
    }
    return 0;
}

/* ---- Plans --------------------------------------------------------------- */

static void plan_free(struct plan *p)
{
    if (!p) return;
    for (uint32_t i = 0; i < p->count; i++) for (int k = 0; k < PORTS; k++) free(p->step[i].in[k].line);
    free(p->memory);
    free(p);
}

static uint32_t unit_latency(struct sacl_board *b, const struct unit *u)
{
    uint32_t n = 0;
    if (!u->on || !u->pedal) return 0;
    pthread_mutex_lock(&b->lock);
    for (uint32_t i = 0; i < u->pedal->effects; i++) {
        uint32_t l = u->use[i].fx->latency ? u->use[i].fx->latency(u->use[i].state) : 0;
        n += l < b->rate * 2 ? l : b->rate * 2;
    }
    pthread_mutex_unlock(&b->lock);
    return n;
}

/* A plan for these pedals, or 0 and b->why. */
static struct plan *plan_new(struct sacl_board *b, struct unit *const *unit, uint32_t count)
{
    uint32_t late[SACL_BOARD_MOST];
    const size_t port = (size_t)BLOCK * b->channels;
    struct plan *p = calloc(1, sizeof *p);
    if (p) p->memory = calloc(port * PORTS * (count + 1), sizeof(float));
    if (!p || !p->memory) goto no_memory;
    for (uint32_t i = 0; i < count; i++) {
        struct step *s = &p->step[i];
        const struct unit *u = unit[i];
        p->count = i + 1;
        s->u = unit[i];
        s->on = u->on && u->pedal;
        s->ins = u->pedal ? u->pedal->ins : u->c.count ? u->c.count : 1;
        s->outs = u->pedal ? u->pedal->outs : MISSING_OUTS;
        uint32_t came[PORTS] = { 0 };
        late[i] = 0;
        for (uint32_t k = 0; k < PORTS; k++) {
            s->port[k] = p->memory + port * (i * PORTS + k);
            s->in[k].from = NOTHING;
            if (k >= s->ins) continue;
            if (k >= u->c.count) {               /* the first: the pedal before it */
                if (k || u->c.count) continue;
                s->in[k].from = i ? (int)i - 1 : BOARD;
            } else if (!strcmp(u->c.in[k].from, "input")) {
                s->in[k].from = BOARD;
                if (u->c.in[k].out) { because(b, u->id, ": ", "the board has one input"); goto no; }
            } else if (u->c.in[k].from[0]) {
                int from = NOTHING;
                for (uint32_t j = 0; j < i; j++) if (!strcmp(unit[j]->id, u->c.in[k].from)) from = (int)j;
                if (from == NOTHING) {
                    char w[80];
                    snprintf(w, sizeof w, "%s: nothing before it is called ", u->id);
                    because(b, w, "", u->c.in[k].from);
                    goto no;
                }
                if (u->c.in[k].out >= p->step[from].outs) { because(b, u->id, ": no such output of ", u->c.in[k].from); goto no; }
                s->in[k].from = from;
                s->in[k].out = u->c.in[k].out;
            }
            if (s->in[k].from >= 0) came[k] = late[s->in[k].from];
            if (s->in[k].from != NOTHING && came[k] > late[i]) late[i] = came[k];
        }
        for (uint32_t k = 0; k < s->ins; k++) {
            s->in[k].wait = s->in[k].from == NOTHING ? 0 : late[i] - came[k];
            if (s->in[k].wait && !(s->in[k].line = calloc((size_t)s->in[k].wait * b->channels, sizeof(float)))) goto no_memory;
        }
        late[i] += s->late = unit_latency(b, u);
    }
    p->latency = count ? late[count - 1] : 0;
    return p;
no_memory:
    because(b, "not enough memory", "", "");
no:
    plan_free(p);
    return 0;
}

/* The next plan is this one. Before any sound there is nothing to fade. */
static void take(struct sacl_board *b, struct plan *p)
{
    struct plan *unused;
    pthread_mutex_lock(&b->lock);
    if (b->ran) { unused = b->next; b->next = p; }
    else { unused = b->now; b->now = p; }
    pthread_mutex_unlock(&b->lock);
    plan_free(unused);
}

/* Try the board with these pedals, and keep to it if that can be. */
static const char *change(struct sacl_board *b, struct unit *const *unit, uint32_t count)
{
    struct plan *p = plan_new(b, unit, count);
    if (!p) return b->why;
    for (uint32_t i = 0; i < b->count; i++) {
        int stays = 0;
        for (uint32_t k = 0; k < count; k++) stays |= unit[k] == b->unit[i];
        if (!stays) { b->unit[i]->next = b->gone; b->gone = b->unit[i]; }
    }
    memmove(b->unit, unit, count * sizeof *unit);
    b->count = count;
    take(b, p);
    return 0;
}

/* ---- The sound ------------------------------------------------------------ */

static void bring(struct sacl_board *b, struct plan *p, struct step *s, uint32_t k, uint32_t n)
{
    const uint32_t ch = b->channels;
    float *to = s->port[k];
    if (k >= s->ins || s->in[k].from == NOTHING) { memset(to, 0, n * ch * sizeof *to); return; }
    const float *from = s->in[k].from == BOARD ? b->input : p->step[s->in[k].from].port[s->in[k].out];
    if (!s->in[k].wait) { memcpy(to, from, n * ch * sizeof *to); return; }
    float *line = s->in[k].line;
    uint32_t at = s->in[k].at;
    for (uint32_t i = 0; i < n; i++) {
        for (uint32_t c = 0; c < ch; c++) { float x = from[i * ch + c]; to[i * ch + c] = line[at * ch + c]; line[at * ch + c] = x; }
        if (++at == s->in[k].wait) at = 0;
    }
    s->in[k].at = at;
}

static void run(struct sacl_board *b, struct step *s, uint32_t n)
{
    struct unit *u = s->u;
    const uint32_t ch = b->channels;
    uint32_t have = s->ins;
    double start = seconds();
    for (uint32_t i = 0; i < u->pedal->effects; i++) {
        struct use *e = &u->use[i];
        const uint32_t ins = e->fx->ports ? e->fx->ports->ins : 1, outs = e->fx->ports ? e->fx->ports->outs : 1;
        for (uint32_t k = have; k < ins; k++) memset(s->port[k], 0, n * ch * sizeof(float));
        have = outs;
        if (e->fault == SACL_FINE) {
            if (e->fx->ports) e->fx->ports->process(e->state, s->port, n);
            else e->fx->process(e->state, s->port[0], n);
            if (e->cell && sacl_cell_fault(e->state) != SACL_FINE) e->fault = sacl_cell_fault(e->state);
        }
        for (uint32_t k = 0; k < outs; k++) sacl_guard(&e->fault, s->port[k], n * ch);
        if (e->fault != SACL_FINE) for (uint32_t k = 0; k < outs; k++) memset(s->port[k], 0, n * ch * sizeof(float));
    }
    float part = (float)((seconds() - start) * b->rate / n);
    u->load += (part - u->load) * 0.05f;
    /* One late block may be the computer's doing. */
    if (part > 1) u->slow++; else if (u->slow) u->slow--;
    if (b->watch && u->slow > SLOW) {
        u->slow = 0;
        for (uint32_t i = 0; i < u->pedal->effects; i++) if (u->use[i].fault == SACL_FINE) u->use[i].fault = SACL_TOO_SLOW;
    }
}

static void block(struct sacl_board *b, float *x, uint32_t n)
{
    struct plan *p = b->now;
    const uint32_t ch = b->channels;
    if (!p || !p->count) return;
    memcpy(b->input, x, n * ch * sizeof *x);
    for (uint32_t i = 0; i < p->count; i++) {
        struct step *s = &p->step[i];
        for (uint32_t k = 0; k < s->ins; k++) bring(b, p, s, k, n);
        if (s->on) run(b, s, n);
        else for (uint32_t k = s->ins; k < s->outs; k++) memcpy(s->port[k], s->port[s->ins - 1], n * ch * sizeof *x);
    }
    memcpy(x, p->step[p->count - 1].port[0], n * ch * sizeof *x);
}

void sacl_board_process(struct sacl_board *b, float *x, uint32_t count)
{
    const uint32_t ch = b->channels;
    while (count) {
        uint32_t n = count < BLOCK ? count : BLOCK;
        pthread_mutex_lock(&b->lock);
        b->ran = 1;
        if (b->next && b->gain <= 0) {
            if (b->now) { b->now->next = b->old; b->old = b->now; }
            b->now = b->next;
            b->next = 0;
        }
        const int down = b->next != 0;
        if (down) {                     /* a block ends where the fade does */
            uint32_t left = (uint32_t)ceilf(b->gain / b->step);
            if (left && left < n) n = left;
        }
        block(b, x, n);
        if (down || b->gain < 1)
            for (uint32_t i = 0; i < n; i++) {
                b->gain = down ? b->gain - b->step : b->gain + b->step;
                if (b->gain > 1) b->gain = 1;
                if (b->gain < b->step / 2) b->gain = 0;
                for (uint32_t c = 0; c < ch; c++) x[i * ch + c] *= b->gain;
            }
        pthread_mutex_unlock(&b->lock);
        x += n * ch;
        count -= n;
    }
}

/* ---- The rest -------------------------------------------------------------- */

struct sacl_board *sacl_board_new(struct sacl_shelf *shelf, uint32_t rate, uint32_t channels, const struct sacl_board_to *to)
{
    if (rate < 4000 || rate > 192000 || channels < 1 || channels > 2) return 0;
    struct sacl_board *b = calloc(1, sizeof *b);
    if (!b) return 0;
    b->shelf = shelf;
    b->rate = rate;
    b->channels = channels;
    if (to) b->to = *to;
    strcpy(b->name, "Board");
    b->gain = 1;
    b->step = 1 / (FADE * (float)rate);
    pthread_mutex_init(&b->lock, 0);
    return b;
}

/* What an effect sends, all there is. */
static void sent(struct sacl_board *b, struct unit *u, struct use *s, int over)
{
    float x[BLOCK * 2];
    char name[sizeof s->channel], path[SACL_RECORD_PATH];
    const char *why, *p;
    for (;;) {
        uint32_t n = 0;
        name[0] = path[0] = 0;
        if (!over) {
            pthread_mutex_lock(&b->lock);
            if ((p = s->fx->send->name(s->state))) snprintf(name, sizeof name, "%s", p);
            if ((p = s->fx->send->file(s->state))) snprintf(path, sizeof path, "%s", p);
            n = s->fx->send->take(s->state, x, BLOCK);
            pthread_mutex_unlock(&b->lock);
        }
        if (!path[0] && s->record->open && (why = sacl_record_end(s->record))) say(b, u->id, 0, why);
        if (s->channel[0] && strcmp(s->channel, name)) {
            if (b->to.channel) b->to.channel(b->to.user, u->id, s->channel, 0, 0);
            s->channel[0] = 0;
        }
        if (!n) return;
        if (path[0]) {
            why = sacl_record_put(s->record, path, x, n);
            if (why && !s->told) say(b, u->id, path, why);
            s->told = why != 0;
        }
        if (name[0]) {
            enum sacl_fault fault = SACL_FINE;
            if (b->to.channel && sacl_guard(&fault, x, n * b->channels) == SACL_FINE) b->to.channel(b->to.user, u->id, name, x, n);
            strcpy(s->channel, name);
        }
    }
}

static int in_plan(const struct plan *p, const struct unit *u)
{
    for (uint32_t i = 0; p && i < p->count; i++) if (p->step[i].u == u) return 1;
    return 0;
}

void sacl_board_tidy(struct sacl_board *b)
{
    int late = 0;
    pthread_mutex_lock(&b->lock);
    struct plan *old = b->old, *newest = b->next ? b->next : b->now;
    b->old = 0;
    /* gone: in the plan that still fades out, perhaps */
    struct unit *drop = 0;
    for (struct unit **at = &b->gone, *u; (u = *at);)
        if (in_plan(b->now, u) || in_plan(b->next, u)) at = &u->next;
        else { *at = u->next; u->next = drop; drop = u; }
    pthread_mutex_unlock(&b->lock);
    for (struct plan *p; (p = old); ) { old = p->next; plan_free(p); }
    for (struct unit *u; (u = drop); ) { drop = u->next; unit_free(b, u); }

    for (uint32_t i = 0; i < b->count; i++) {
        struct unit *u = b->unit[i];
        for (uint32_t k = 0; u->pedal && k < u->pedal->effects; k++) {
            struct use *s = &u->use[k];
            if (s->cell && sacl_cell_fault(s->state) != SACL_FINE) {     /* (not only process() can crash) */
                pthread_mutex_lock(&b->lock);
                s->fault = sacl_cell_fault(s->state);
                pthread_mutex_unlock(&b->lock);
            }
            if (s->fx->send) sent(b, u, s, !u->on);
            for (void *was = s; s->fx->files && s->fx->files->collect && was;) {
                pthread_mutex_lock(&b->lock);
                was = s->fx->files->collect(s->state);
                pthread_mutex_unlock(&b->lock);
                if (was) s->fx->files->unload(was);
            }
        }
    }
    /* An effect may be later than it was: the ways are lined up anew. */
    if (b->count) {
        for (uint32_t i = 0; i < b->count; i++) late |= unit_latency(b, b->unit[i]) != newest->step[i].late;
        struct plan *p = late ? plan_new(b, b->unit, b->count) : 0;
        if (p) take(b, p);
    }
}

void sacl_board_free(struct sacl_board *b)
{
    if (!b) return;
    for (uint32_t i = 0; i < b->count; i++)
        for (uint32_t k = 0; b->unit[i]->pedal && k < b->unit[i]->pedal->effects; k++)
            if (b->unit[i]->use[k].fx->send) sent(b, b->unit[i], &b->unit[i]->use[k], !b->unit[i]->on);
    for (uint32_t i = 0; i < b->count; i++) unit_free(b, b->unit[i]);
    for (struct unit *u; (u = b->gone);) { b->gone = u->next; unit_free(b, u); }
    for (struct plan *p; (p = b->old);) { b->old = p->next; plan_free(p); }
    plan_free(b->now);
    plan_free(b->next);
    pthread_mutex_destroy(&b->lock);
    free(b);
}

/* ---- Settings --------------------------------------------------------------- */

static const char *load_file(struct sacl_board *b, struct use *s, uint32_t param, const char *path)
{
    const struct sacl_param *p = &s->fx->params[param];
    struct wav w;
    char *copy = strdup(path);
    const char *why = copy ? wav_read(path, b->rate, b->channels, (uint32_t)(p->max * (float)b->rate), &w) : "not enough memory";
    if (why) { free(copy); return because(b, path, ": ", why); }
    void *made = s->fx->files->load(s->state, param, w.frames, w.count);
    free(w.frames);
    if (!made) { free(copy); return s->cell && sacl_cell_fault(s->state) != SACL_FINE ? "the pedal crashed" : "not enough memory"; }
    pthread_mutex_lock(&b->lock);
    int taken = s->fx->files->install(s->state, param, made);
    pthread_mutex_unlock(&b->lock);
    if (!taken) { s->fx->files->unload(made); free(copy); return "the pedal cannot take a file now"; }
    free(s->file[param]);
    s->file[param] = copy;
    return 0;
}

/* What a recording switch or a file changes: the SACL_SAVEs whose names end
   in the same number (slot2, file2, save2), or all, if it has none. */
static void mark_unsaved(struct use *s, uint32_t param, int unsaved)
{
    const char *id = s->fx->params[param].id, *n = id + strcspn(id, "0123456789");
    for (uint32_t k = 0; k < s->fx->param_count; k++) {
        const char *other = s->fx->params[k].id;
        if (s->fx->params[k].flags & SACL_SAVE && (!*n || !strcmp(n, other + strcspn(other, "0123456789")))) s->unsaved[k] = (char)unsaved;
    }
}

/* `opening`: from a board, that starts nothing. */
static const char *put(struct sacl_board *b, struct unit *u, const char *what, const struct json *v, int opening)
{
    uint32_t param;
    if (!u->pedal) return "the pedal is not installed";
    struct use *s = setting(u, what, &param);
    if (!s) return "no such setting";
    const struct sacl_param *p = &s->fx->params[param];
    if (p->flags & (SACL_OUTPUT | SACL_SAVE)) return "it is not a setting";
    if (opening && p->flags & (SACL_LIVE | SACL_TRIGGER)) return "a board never starts it by itself";
    if (p->flags & (SACL_TEXT | SACL_FILE)) {
        if (v->type != JSON_TEXT) return "it is words";
        if (p->flags & SACL_FILE) {
            const char *why = v->text[0] ? load_file(b, s, param, v->text) : "it is the name of a file";
            if (!why) mark_unsaved(s, param, 0);
            return why;
        }
        pthread_mutex_lock(&b->lock);
        s->fx->text->set(s->state, param, v->text);
        pthread_mutex_unlock(&b->lock);
        return 0;
    }
    float x = 0;
    int good = 0;
    if (p->choices && v->type == JSON_TEXT) {
        for (int i = 0; i <= (int)(p->max - p->min) && !good; i++) if (!strcmp(p->choices[i], v->text)) { x = p->min + (float)i; good = 1; }
        if (!good) return "no such choice";
    } else {
        if (v->type != JSON_NUMBER) return p->choices ? "it is one of its choices" : "it is a number";
        x = (float)v->number;
        if (!(x >= p->min && x <= p->max)) return "the number is outside its range";
        if (p->flags & SACL_WHOLE && x != floorf(x)) return "it is a whole number";
    }
    pthread_mutex_lock(&b->lock);
    s->fx->set(s->state, param, x);
    pthread_mutex_unlock(&b->lock);
    if (p->flags & SACL_LIVE && x >= p->max) mark_unsaved(s, param, 1);
    return 0;
}

const char *sacl_board_set(struct sacl_board *b, const char *id, const char *what, const char *value)
{
    uint32_t param;
    struct unit *u = find(b, id, 0);
    if (!u) return "no such pedal on the board";
    struct use *s = setting(u, what, &param);
    char *end;
    struct json v = { .type = JSON_TEXT, .text = (char *)value };
    if (s && !(s->fx->params[param].flags & (SACL_TEXT | SACL_FILE))) {
        double x = strtod(value, &end);
        if (end != value && !*end) { v.type = JSON_NUMBER; v.number = x; v.text = 0; }
    }
    const char *why = put(b, u, what, &v, 0);
    /* A choice may be called "2". */
    if (why && s && v.type == JSON_NUMBER && s->fx->params[param].choices) { v.type = JSON_TEXT; v.text = (char *)value; if (!put(b, u, what, &v, 0)) why = 0; }
    return why;
}

const char *sacl_board_save(struct sacl_board *b, const char *id, const char *what, const char *path)
{
    float x[BLOCK * 2];
    struct wav_out w;
    struct unit *u = find(b, id, 0);
    uint32_t param, n, from = 0;
    const char *why;
    if (!u) return "no such pedal on the board";
    struct use *s = setting(u, what, &param);
    if (!s || !(s->fx->params[param].flags & SACL_SAVE)) return "it has nothing to save";
    pthread_mutex_lock(&b->lock);
    int any = s->fx->get(s->state, param) > 0;
    pthread_mutex_unlock(&b->lock);
    if (!any) return "there is nothing to save now";
    if ((why = wav_begin(&w, path, b->rate, b->channels))) return because(b, path, ": ", why);
    for (;; from += n) {
        pthread_mutex_lock(&b->lock);
        n = s->fx->files->save(s->state, param, from, x, BLOCK);
        pthread_mutex_unlock(&b->lock);
        if (!n || n == SACL_CHANGED) break;
        if ((why = wav_more(&w, x, n))) { wav_end(&w, 0); return because(b, path, ": ", why); }
    }
    if ((why = wav_end(&w, n != SACL_CHANGED))) return because(b, path, ": ", why);
    if (n == SACL_CHANGED) return "it changed meanwhile";
    s->unsaved[param] = 0;
    return 0;
}

/* ---- Changes ---------------------------------------------------------------- */

const char *sacl_board_add(struct sacl_board *b, const char *pedal, const char *own, uint32_t at)
{
    char id[64];
    struct unit *unit[SACL_BOARD_MOST], *u;
    const char *why;
    if (b->count == SACL_BOARD_MOST) return "the board is full";
    const struct sacl_pedal *p = sacl_shelf_find(b->shelf, pedal, &why);
    if (!p) return because(b, pedal, ": ", why);
    if (own) {
        if (!sacl_id_good(own) || !strcmp(own, "input")) return "that name cannot be";
        if (find(b, own, 0)) return "that name is taken";
        strcpy(id, own);
    } else {
        snprintf(id, sizeof id, "%.27s", pedal);
        for (int i = 2; find(b, id, 0) || !strcmp(id, "input"); i++) snprintf(id, sizeof id, "%.27s-%d", pedal, i);
    }
    if (!(u = unit_new(b, id, pedal, p, &why))) return why;
    if (at > b->count) at = b->count;
    memcpy(unit, b->unit, sizeof unit);
    memmove(unit + at + 1, unit + at, (b->count - at) * sizeof *unit);
    unit[at] = u;
    if ((why = change(b, unit, b->count + 1))) unit_free(b, u);
    return why;
}

const char *sacl_board_remove(struct sacl_board *b, const char *id)
{
    uint32_t at;
    struct unit *unit[SACL_BOARD_MOST], *u = find(b, id, &at);
    if (!u) return "no such pedal on the board";
    /* Who listened to it hears what it heard, as if it were off. */
    struct cables *was = malloc(sizeof *was * (b->count - at));
    if (!was) return "not enough memory";
    for (uint32_t i = at + 1; i < b->count; i++) {
        struct unit *o = b->unit[i];
        was[i - at - 1] = o->c;
        for (uint32_t k = 0; k < o->c.count; k++) {
            if (strcmp(o->c.in[k].from, id)) continue;
            uint32_t ins = u->pedal ? u->pedal->ins : u->c.count ? u->c.count : 1, in = o->c.in[k].out < ins ? o->c.in[k].out : ins - 1;
            if (in < u->c.count) o->c.in[k] = u->c.in[in];
            else if (in || u->c.count) o->c.in[k].from[0] = 0;
            else { strcpy(o->c.in[k].from, at ? b->unit[at - 1]->id : "input"); o->c.in[k].out = 0; }
        }
    }
    /* The one after it, too, if it has no cables named: what it hears now
       is the pedal before, which is what a pedal that is off lets through
       unless that one has cables of its own. */
    if (at + 1 < b->count && !b->unit[at + 1]->c.count && u->c.count) {
        b->unit[at + 1]->c.count = 1;
        b->unit[at + 1]->c.in[0] = u->c.in[0];
    }
    memcpy(unit, b->unit, sizeof unit);
    memmove(unit + at, unit + at + 1, (b->count - at - 1) * sizeof *unit);
    char gone[SACL_ID];
    strcpy(gone, id);                   /* (`id` may be the pedal's own) */
    const char *why = change(b, unit, b->count - 1);
    if (why)
        for (uint32_t i = at + 1; i < b->count; i++) b->unit[i]->c = was[i - at - 1];
    else sacl_board_unlink(b, gone, 0);
    free(was);
    return why;
}

const char *sacl_board_move(struct sacl_board *b, const char *id, uint32_t to)
{
    uint32_t at;
    struct unit *unit[SACL_BOARD_MOST], *u = find(b, id, &at);
    if (!u) return "no such pedal on the board";
    if (to >= b->count) to = b->count - 1;
    if (to == at) return 0;
    memcpy(unit, b->unit, sizeof unit);
    memmove(unit + at, unit + at + 1, (b->count - at - 1) * sizeof *unit);
    memmove(unit + to + 1, unit + to, (b->count - 1 - to) * sizeof *unit);
    unit[to] = u;
    return change(b, unit, b->count);
}

const char *sacl_board_switch(struct sacl_board *b, const char *id, int on)
{
    struct unit *u = find(b, id, 0);
    if (!u) return "no such pedal on the board";
    if (u->on == !!on) return 0;
    u->on = !!on;
    const char *why = change(b, b->unit, b->count);
    if (why) u->on = !on;
    return why;
}

/* "PEDAL:2" */
static const char *cable(struct unit *u, uint32_t k, const char *from)
{
    const char *colon = strchr(from, ':');
    size_t n = colon ? (size_t)(colon - from) : strlen(from);
    if (!n || n >= SACL_ID) return "no such pedal before it";
    memcpy(u->c.in[k].from, from, n);
    u->c.in[k].from[n] = 0;
    u->c.in[k].out = 0;
    if (!colon) return 0;
    if (colon[1] < '1' || colon[1] > '0' + PORTS || colon[2]) return "no such output";
    u->c.in[k].out = (uint32_t)(colon[1] - '1');
    return 0;
}

const char *sacl_board_cable(struct sacl_board *b, const char *id, uint32_t input, const char *from)
{
    uint32_t at;
    struct unit *u = find(b, id, &at);
    if (!u) return "no such pedal on the board";
    if (input >= (u->pedal ? u->pedal->ins : PORTS)) return "it has no such input";
    struct cables was = u->c;
    const char *why = 0;
    if (!u->c.count) {                   /* what was as usual now has a name */
        strcpy(u->c.in[0].from, at ? b->unit[at - 1]->id : "input");
        u->c.in[0].out = 0;
        u->c.count = 1;
    }
    for (; u->c.count <= input; u->c.count++) u->c.in[u->c.count].from[0] = 0;
    if (from) why = cable(u, input, from); else u->c.in[input].from[0] = 0;
    if (!why) why = change(b, b->unit, b->count);
    if (why) u->c = was;
    return why;
}

/* ---- MIDI -------------------------------------------------------------------- */

const char *sacl_board_link(struct sacl_board *b, const struct sacl_link *l)
{
    uint32_t param, i = 0;
    struct unit *u = find(b, l->id, 0);
    if (!u) return "no such pedal on the board";
    struct use *s = l->what[0] ? setting(u, l->what, &param) : 0;
    if (l->what[0] && u->pedal && !s) return "no such setting";
    /* (What a pedal that is not installed has is not known: it is kept.) */
    const char *why = l->what[0] && !s ? 0 : link_wrong(l, s ? &s->fx->params[param] : 0);
    if (why) return why;
    while (i < b->links && !link_same(&b->link[i], l)) i++;
    if (i == SACL_LINKS_MOST) return "the board has too many MIDI links";
    b->link[i] = *l;
    memset(&b->turn[i], 0, sizeof b->turn[i]);
    b->links += i == b->links;
    return 0;
}

static int is_of(const struct sacl_link *l, const char *id, const char *what)
{
    return (!id || !strcmp(l->id, id)) && (!what || !strcmp(l->what, what));
}

uint32_t sacl_board_links(struct sacl_board *b, const char *id, const char *what, struct sacl_link *out, uint32_t most)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < b->links; i++) if (is_of(&b->link[i], id, what)) { if (n < most) out[n] = b->link[i]; n++; }
    return n;
}

void sacl_board_unlink(struct sacl_board *b, const char *id, const char *what)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < b->links; i++) if (!is_of(&b->link[i], id, what)) { b->link[n] = b->link[i]; b->turn[n++] = b->turn[i]; }
    b->links = n;
}

int sacl_board_midi(struct sacl_board *b, const uint8_t *message, int size)
{
    int n = 0;
    for (uint32_t i = 0; i < b->links; i++) {
        const struct sacl_link *l = &b->link[i];
        struct link_turn *t = &b->turn[i];
        struct unit *u = find(b, l->id, 0);
        uint32_t param;
        float now, to;
        if (!u || !link_takes(l, message, size, t)) continue;
        n++;
        if (!l->what[0]) { sacl_board_switch(b, l->id, link_switch(l, t, u->on)); continue; }
        struct use *s = setting(u, l->what, &param);
        if (!s) continue;
        pthread_mutex_lock(&b->lock);
        now = s->fx->get(s->state, param);
        pthread_mutex_unlock(&b->lock);
        if (!link_value(l, t, &s->fx->params[param], now, &to)) continue;
        const struct json v = { .type = JSON_NUMBER, .number = (double)to };
        put(b, u, l->what, &v, 0);
    }
    return n;
}

/* ---- The file ---------------------------------------------------------------- */

static struct unit *read_unit(struct sacl_board *b, const struct json *p, const char **why)
{
    const char *id = json_words(p, "id"), *name = json_words(p, "pedal"), *version = json_words(p, "version"), *w;
    const struct json *on = json_get(p, "on"), *in = json_get(p, "in"), *settings = json_get(p, "settings");
    *why = "a pedal has id, pedal, version and on";
    if (!id || !name || !version || !on || (on->type != JSON_TRUE && on->type != JSON_FALSE)) return 0;
    *why = "a pedal's id or name is not valid";
    if (!sacl_id_good(id) || !sacl_id_good(name) || !strcmp(id, "input")) return 0;
    *why = "a pedal's cables or settings are no good";
    if ((in && in->type != JSON_LIST) || (settings && settings->type != JSON_OBJECT)) return 0;
    const struct sacl_pedal *pedal = sacl_shelf_find(b->shelf, name, &w);
    if (!pedal) say(b, id, name, w);
    struct unit *u = unit_new(b, id, name, pedal, why);
    if (!u) return 0;
    u->on = on->type == JSON_TRUE;
    if (!pedal) snprintf(u->version, sizeof u->version, "%s", version);
    for (const struct json *c = in ? in->child : 0; c; c = c->next) {
        *why = "a pedal has fewer inputs than cables";
        if (u->c.count == (pedal ? pedal->ins : PORTS)) goto no;
        *why = "a pedal's cables or settings are no good";
        if (c->type == JSON_TEXT ? cable(u, u->c.count, c->text) != 0 : c->type != JSON_NULL) goto no;
        u->c.count++;
    }
    *why = "not enough memory";
    if (!pedal) {
        if (settings && !(u->settings = json_copy(settings))) goto no;
    } else for (const struct json *s = settings ? settings->child : 0; s; s = s->next)
        if ((w = put(b, u, s->key, s, 1))) say(b, id, s->key, w);
    *why = 0;
    return u;
no:
    unit_free(b, u);
    return 0;
}

const char *sacl_board_open(struct sacl_board *b, const char *text, size_t size)
{
    const char *why;
    struct unit *unit[SACL_BOARD_MOST];
    uint32_t count = 0;
    struct json *doc = json_read(text, size, &why);
    if (!doc) return because(b, "it is not a board: ", "", why);
    const struct json *format = json_get(doc, "format"), *p = json_get(doc, "pedals");
    const char *kind = json_words(doc, "kind"), *name = json_words(doc, "name");
    why = 0;
    if (!format || format->type != JSON_NUMBER || format->number != 1 || !kind || strcmp(kind, "board")) why = "it is not a board of format 1";
    else if (!name || !p || p->type != JSON_LIST) why = "a board has a name and pedals";
    for (p = p ? p->child : 0; !why && p; p = p->next) {
        if (count == SACL_BOARD_MOST) { why = "it has too many pedals"; break; }
        struct unit *u = read_unit(b, p, &why);
        if (!u) break;
        for (uint32_t i = 0; i < count; i++) if (!strcmp(unit[i]->id, u->id)) why = "two of its pedals have the same id";
        unit[count++] = u;
    }
    if (!why) why = change(b, unit, count);
    if (why) while (count) unit_free(b, unit[--count]);
    else {
        const struct json *midi = json_get(doc, "midi");
        struct sacl_link l;
        const char *w = 0;
        snprintf(b->name, sizeof b->name, "%s", name);
        b->links = 0;
        if (midi && midi->type != JSON_LIST) say(b, "midi", 0, "it is not a list of links");
        else for (const struct json *j = midi ? midi->child : 0; j; j = j->next)
            if (!link_read(j, &l)) say(b, "midi", 0, "a link that is none");
            else if ((w = sacl_board_link(b, &l))) say(b, "midi", l.what[0] ? l.what : l.id, w);
    }
    json_free(doc);
    return why;
}

static struct json *new_float(float v)          /* 0.7, not 0.699999988 */
{
    char s[40];
    for (int digits = 1; digits <= 9; digits++) {
        snprintf(s, sizeof s, "%.*g", digits, v);
        if (strtof(s, 0) == v) break;
    }
    return json_new_number(strtod(s, 0));
}

static struct json *settings_of(struct sacl_board *b, struct unit *u, int *bad)
{
    struct json *o = json_new(JSON_OBJECT);
    for (uint32_t i = 0; u->pedal && i < u->pedal->effects; i++)
        for (uint32_t k = 0; k < u->use[i].fx->param_count; k++) {
            struct use *s = &u->use[i];
            const struct sacl_param *p = &s->fx->params[k];
            char key[2 * SACL_ID + 64];
            struct json *v = 0;
            if (p->flags & (SACL_OUTPUT | SACL_TRIGGER | SACL_SAVE | SACL_LIVE)) continue;
            snprintf(key, sizeof key, "%s.%s", u->pedal->chain[i].id, p->id);
            if (p->flags & SACL_FILE) {
                if (!s->file[k]) continue;
                v = json_new_text(s->file[k]);
            } else if (p->flags & SACL_TEXT) {
                pthread_mutex_lock(&b->lock);
                v = json_new_text(s->fx->text->get(s->state, k));
                pthread_mutex_unlock(&b->lock);
            } else {
                pthread_mutex_lock(&b->lock);
                float x = s->fx->get(s->state, k);
                pthread_mutex_unlock(&b->lock);
                if (x == s->first[k]) continue;
                v = p->choices ? json_new_text(p->choices[(int)(x - p->min)]) : new_float(x);
            }
            json_add(o, key, v, bad);
        }
    return o;
}

char *sacl_board_text(struct sacl_board *b)
{
    int bad = 0;
    struct json *doc = json_new(JSON_OBJECT);
    json_add(doc, "format", json_new_number(1), &bad);
    json_add(doc, "kind", json_new_text("board"), &bad);
    json_add(doc, "name", json_new_text(b->name), &bad);
    struct json *pedals = json_add(doc, "pedals", json_new(JSON_LIST), &bad);
    for (uint32_t i = 0; i < b->count && !bad; i++) {
        struct unit *u = b->unit[i];
        struct json *o = json_add(pedals, 0, json_new(JSON_OBJECT), &bad);
        json_add(o, "id", json_new_text(u->id), &bad);
        json_add(o, "pedal", json_new_text(u->name), &bad);
        json_add(o, "version", json_new_text(u->version), &bad);
        json_add(o, "on", json_new(u->on ? JSON_TRUE : JSON_FALSE), &bad);
        if (u->c.count) {
            struct json *in = json_add(o, "in", json_new(JSON_LIST), &bad);
            for (uint32_t k = 0; k < u->c.count; k++) {
                char s[SACL_ID + 8];
                snprintf(s, sizeof s, u->c.in[k].out ? "%s:%u" : "%s", u->c.in[k].from, u->c.in[k].out + 1);
                json_add(in, 0, u->c.in[k].from[0] ? json_new_text(s) : json_new(JSON_NULL), &bad);
            }
        }
        json_add(o, "settings", u->settings ? json_copy(u->settings) : settings_of(b, u, &bad), &bad);
    }
    struct json *midi = b->links ? json_add(doc, "midi", json_new(JSON_LIST), &bad) : 0;
    for (uint32_t i = 0; i < b->links && !bad; i++) json_add(midi, 0, link_json(&b->link[i], new_float, &bad), &bad);
    char *s = bad ? 0 : json_print(doc);
    json_free(doc);
    return s;
}

/* ---- To show it -------------------------------------------------------------- */

uint32_t sacl_board_count(struct sacl_board *b) { return b->count; }

int sacl_board_look(struct sacl_board *b, uint32_t at, struct sacl_board_pedal *out)
{
    if (at >= b->count) return 0;
    struct unit *u = b->unit[at];
    *out = (struct sacl_board_pedal){ u->id, u->name, u->pedal, u->on, SACL_FINE, 0 };
    pthread_mutex_lock(&b->lock);
    out->load = u->on && u->pedal ? u->load : 0;
    for (uint32_t i = 0; u->pedal && i < u->pedal->effects; i++) if (out->fault == SACL_FINE) out->fault = u->use[i].fault;
    pthread_mutex_unlock(&b->lock);
    return 1;
}

int sacl_board_get(struct sacl_board *b, const char *id, const char *what, float *value)
{
    uint32_t param;
    struct unit *u = find(b, id, 0);
    struct use *s = u ? setting(u, what, &param) : 0;
    if (!s || s->fx->params[param].flags & SACL_TEXT) return 0;
    pthread_mutex_lock(&b->lock);
    *value = s->fx->get(s->state, param);
    pthread_mutex_unlock(&b->lock);
    return 1;
}

int sacl_board_unsaved(struct sacl_board *b, const char *id)
{
    struct unit *u = find(b, id, 0);
    int any = 0;
    for (uint32_t i = 0; u && u->pedal && i < u->pedal->effects; i++) {
        struct use *s = &u->use[i];
        pthread_mutex_lock(&b->lock);
        for (uint32_t k = 0; k < s->fx->param_count; k++)
            any |= s->fx->params[k].flags & SACL_SAVE && s->unsaved[k] && s->fx->get(s->state, k) > 0;
        pthread_mutex_unlock(&b->lock);
    }
    return any;
}

int sacl_board_words(struct sacl_board *b, const char *id, const char *what, char *out, size_t size)
{
    uint32_t param;
    struct unit *u = find(b, id, 0);
    struct use *s = u ? setting(u, what, &param) : 0;
    const char *w = 0;
    if (!s) return 0;
    pthread_mutex_lock(&b->lock);
    if (s->fx->params[param].flags & SACL_TEXT) w = s->fx->text->get(s->state, param);
    else if (s->fx->params[param].flags & SACL_FILE) w = s->file[param];
    if (w) snprintf(out, size, "%s", w);
    pthread_mutex_unlock(&b->lock);
    return w != 0;
}

int sacl_board_hears(struct sacl_board *b, const char *id, uint32_t input, uint32_t *output, int *usual)
{
    uint32_t at, from;
    struct unit *u = find(b, id, &at);
    *output = 0;
    *usual = 1;
    if (!u) return -2;
    if (!u->c.count) return input ? -2 : (int)at - 1;
    *usual = 0;
    if (input >= u->c.count || !u->c.in[input].from[0]) return -2;
    *output = u->c.in[input].out;
    return find(b, u->c.in[input].from, &from) ? (int)from : -1;
}

const char *sacl_board_name(struct sacl_board *b) { return b->name; }
void sacl_board_rename(struct sacl_board *b, const char *name) { snprintf(b->name, sizeof b->name, "%s", name); }

/* A new process for an effect whose own is gone. */
static const char *anew(struct sacl_board *b, struct use *s)
{
    const struct sacl_effect *fx = s->fx;
    const char *w, *why = 0;
    void *old = s->state, *new = sacl_cell_new(fx, b->rate, b->channels);
    if (!new) return "it does not start again";
    for (uint32_t k = 0; k < fx->param_count; k++) {
        const uint32_t flags = fx->params[k].flags;
        if (flags & (SACL_OUTPUT | SACL_TRIGGER | SACL_FILE | SACL_SAVE | SACL_LIVE)) continue;
        if (!(flags & SACL_TEXT)) fx->set(new, k, fx->get(old, k));
        else if ((w = fx->text->get(old, k))) fx->text->set(new, k, w);
    }
    pthread_mutex_lock(&b->lock);
    s->state = new;
    pthread_mutex_unlock(&b->lock);
    fx->destroy(old);
    memset(s->unsaved, 0, fx->param_count);
    for (uint32_t k = 0; k < fx->param_count; k++) {
        char *path = s->file[k];
        if (!path) continue;
        s->file[k] = 0;
        if ((w = load_file(b, s, k, path))) why = w;
        free(path);
    }
    return why;
}

const char *sacl_board_revive(struct sacl_board *b, const char *id)
{
    struct unit *u = find(b, id, 0);
    const char *why = 0, *w;
    for (uint32_t i = 0; u && u->pedal && i < u->pedal->effects; i++) {
        struct use *s = &u->use[i];
        if (s->cell && sacl_cell_fault(s->state) != SACL_FINE) {
            if ((w = anew(b, s))) why = w;
            if (sacl_cell_fault(s->state) != SACL_FINE) continue;
        }
        pthread_mutex_lock(&b->lock);
        s->fault = SACL_FINE;
        u->slow = 0;
        pthread_mutex_unlock(&b->lock);
    }
    return why;
}

void sacl_board_watch(struct sacl_board *b, int on)
{
    pthread_mutex_lock(&b->lock);
    b->watch = on;
    pthread_mutex_unlock(&b->lock);
}

uint32_t sacl_board_latency(struct sacl_board *b)
{
    pthread_mutex_lock(&b->lock);
    struct plan *p = b->next ? b->next : b->now;
    uint32_t n = p ? p->latency : 0;
    pthread_mutex_unlock(&b->lock);
    return n;
}

uint32_t sacl_board_tail(struct sacl_board *b)
{
    uint64_t all = 0;
    pthread_mutex_lock(&b->lock);
    for (uint32_t i = 0; i < b->count; i++) {
        struct unit *u = b->unit[i];
        for (uint32_t k = 0; u->pedal && u->on && k < u->pedal->effects; k++) {
            uint32_t t = u->use[k].fx->tail && u->use[k].fault == SACL_FINE ? u->use[k].fx->tail(u->use[k].state) : 0;
            all = t == SACL_FOREVER ? SACL_FOREVER : all + t;
            if (t == SACL_FOREVER) { i = b->count; break; }
        }
    }
    pthread_mutex_unlock(&b->lock);
    return all > SACL_FOREVER ? SACL_FOREVER : (uint32_t)all;
}
