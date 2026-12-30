/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * cell.c - sacl-cell LIBRARY ID: one effect in a process of its own.
 * src/cell.c starts it, and asks it for all that the effect does.
 */
#include <dlfcn.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#ifndef __LeptOS__
#include <sys/resource.h>
#endif
#include "atom.h"
#include "cell.h"
#include "shelf.h"
#include "wire.h"

#ifdef __LeptOS__
const size_t posix_stack_size = 256 * 1024;
#endif

static const struct sacl_effect *fx;
static void *state;
static uint32_t channels;

/* A sound file on its way in; `made` once load() is through. */
static float *file;
static uint32_t file_count, file_param;
static void *made;
static atom_int working, ready;

static void *work(void *unused)
{
    made = fx->files->load(state, file_param, file, file_count);
    ready = 1;
    return unused;
}

static void unload(void)
{
    if (made) fx->files->unload(made);
    made = 0;
}

static char *put_words(char *at, const char *end, const char *s)
{
    const size_t n = strlen(s ? s : "") + 1;
    if (!at || n > (size_t)(end - at)) return 0;
    memcpy(at, s ? s : "", n);
    return at + n;
}

static uint32_t about(char *to, const char *end)
{
    struct cell_about a = { fx->api, fx->param_count, fx->ports ? fx->ports->ins : 1, fx->ports ? fx->ports->outs : 1,
                            (fx->files ? CELL_HAS_FILES : 0) | (fx->text ? CELL_HAS_TEXT : 0) | (fx->send ? CELL_HAS_SEND : 0) | (fx->ports ? CELL_HAS_PORTS : 0) };
    char *at = to;
    memcpy(at, &a, sizeof a);
    at = put_words(put_words(at + sizeof a, end, fx->id), end, fx->name);
    for (uint32_t i = 0; at && i < fx->param_count; i++) {
        const struct sacl_param *p = &fx->params[i];
        struct cell_param q = { p->min, p->max, p->def, p->flags, p->choices && p->max - p->min < 256 ? (uint32_t)(p->max - p->min) + 1 : 0 };
        if ((size_t)(end - at) < sizeof q) return 0;
        memcpy(at, &q, sizeof q);
        at = put_words(put_words(put_words(at + sizeof q, end, p->id), end, p->name), end, p->unit);
        for (uint32_t c = 0; at && c < q.choices; c++) at = put_words(at, end, p->choices[c]);
    }
    return at ? (uint32_t)(at - to) : 0;
}

/* Aligned, as an effect may want it. */
static float sound[SACL_MAX_PORTS][CELL_FRAMES * 2] __attribute__((aligned(16)));

static uint32_t answer(const void *asked, uint32_t size, void *out)
{
    struct cell_call q;
    struct cell_answer a = { 0 };
    const char *more = (const char *)asked + sizeof q;
    const uint32_t values = fx->param_count, head = sizeof a + (state ? values * (uint32_t)sizeof(float) : 0);
    char *to = (char *)out + head, *end = (char *)out + WIRE_MOST;
    uint32_t given = 0;
    const char *s;
    if (size < sizeof q) return 0;
    memcpy(&q, asked, sizeof q);
    size -= (uint32_t)sizeof q;
    const uint32_t bytes = q.count <= 4 * CELL_FRAMES ? q.count * channels * (uint32_t)sizeof(float) : 0;
    if (!state && q.op > CELL_START) return 0;
    if (q.op != CELL_ABOUT && q.op != CELL_START && q.op != CELL_PROCESS && q.op != CELL_SEND && q.param >= values && q.op != CELL_LOAD_READY && q.op != CELL_UNLOAD) return 0;
    switch (q.op) {
    case CELL_ABOUT:
        a.result = (given = about(to, end)) != 0;
        break;
    case CELL_START: {
        if (state) return 0;
        channels = q.param;
        void *made_state = fx->create(q.count, channels);
        if (made_state) {               /* its values come from now on */
            state = made_state;
            to += values * sizeof(float);
        }
        a.result = state != 0;
        break;
    }
    case CELL_SET: fx->set(state, q.param, q.value); a.result = 1; break;
    case CELL_TEXT:
        if (!size || more[size - 1]) return 0;
        fx->text->set(state, q.param, more);
        /* fall through */
    case CELL_WORDS: {
        char *e = put_words(to, end, fx->text->get(state, q.param));
        given = e ? (uint32_t)(e - to) : 0;
        a.result = 1;
        break;
    }
    case CELL_PROCESS: {
        const uint32_t ins = fx->ports ? fx->ports->ins : 1, outs = fx->ports ? fx->ports->outs : 1;
        float *port[SACL_MAX_PORTS];
        if (!q.count || q.count > CELL_FRAMES || size != ins * bytes) return 0;
        for (uint32_t i = 0; i < SACL_MAX_PORTS; i++) port[i] = sound[i];
        for (uint32_t i = 0; i < ins; i++) memcpy(sound[i], more + i * bytes, bytes);
        if (fx->ports) fx->ports->process(state, port, q.count); else fx->process(state, sound[0], q.count);
        for (uint32_t i = 0; i < outs; i++) memcpy(to + i * bytes, sound[i], bytes);
        given = outs * bytes;
        a.result = 1;
        break;
    }
    case CELL_SEND: {
        char name[64] = "", path[512] = "";
        if (q.count > CELL_FRAMES) return 0;
        if ((s = fx->send->name(state))) { strncpy(name, s, sizeof name - 1); }
        if ((s = fx->send->file(state))) { strncpy(path, s, sizeof path - 1); }
        a.result = fx->send->take(state, sound[0], q.count);
        char *e = put_words(put_words(to, end, name), end, path);
        memcpy(e, sound[0], a.result * channels * sizeof(float));
        given = (uint32_t)(e - to) + a.result * channels * (uint32_t)sizeof(float);
        break;
    }
    case CELL_LOAD:
        if (working || !fx->files) return 0;
        unload();
        free(file);
        file = q.count <= UINT32_MAX / 8 ? malloc(((size_t)q.count + 1) * channels * sizeof(float)) : 0;
        file_count = q.count;
        file_param = q.param;
        a.result = file != 0;
        break;
    case CELL_LOAD_MORE:
        if (!file || working || !bytes || size != bytes || q.from > file_count || q.count > file_count - q.from) return 0;
        memcpy(file + (size_t)q.from * channels, more, bytes);
        a.result = 1;
        break;
    case CELL_LOAD_MAKE: {              /* sound goes on meanwhile */
        pthread_t t;
        pthread_attr_t at;
        if (!file || working) return 0;
        ready = 0;
        pthread_attr_init(&at);
        pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
        pthread_attr_setstacksize(&at, 256 * 1024);
        working = a.result = !pthread_create(&t, &at, work, 0);
        pthread_attr_destroy(&at);
        break;
    }
    case CELL_LOAD_READY:
        if (!working) return 0;
        if (!ready) { a.result = 1; break; }
        working = 0;
        free(file);
        file = 0;
        a.result = made ? 2 : 0;
        break;
    case CELL_INSTALL:
        if (!made || working) return 0;
        if ((a.result = fx->files->install(state, q.param, made) != 0)) made = 0;
        break;
    case CELL_UNLOAD: if (!working) unload(); a.result = 1; break;
    case CELL_SAVE:
        if (q.count > CELL_FRAMES) return 0;
        a.result = fx->files->save(state, q.param, q.from, (float *)(void *)sound[0], q.count);
        given = a.result == SACL_CHANGED ? 0 : a.result * channels * (uint32_t)sizeof(float);
        memcpy(to, sound[0], given);
        break;
    default: return 0;
    }
    if (state) {
        if (fx->files) for (void *old; (old = fx->files->collect(state));) fx->files->unload(old);
        a.values = values;
        a.latency = fx->latency ? fx->latency(state) : 0;
        a.tail = fx->tail ? fx->tail(state) : 0;
        for (uint32_t i = 0; i < values; i++) {
            float v = fx->params[i].flags & SACL_TEXT ? 0 : fx->get(state, i);
            memcpy((char *)out + sizeof a + i * sizeof v, &v, sizeof v);
        }
    }
    memcpy(out, &a, sizeof a);
    return (uint32_t)(to - (char *)out) + given;
}

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
#ifndef __LeptOS__
    /* A crash is known as soon as the process is gone, and the sound waits:
       no time for a core file. */
    setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 });
#endif
    fx = sacl_effect_open(argv[1], argv[2]);
    if (!fx) return 1;
    wire_serve(answer);
    return 0;
}
