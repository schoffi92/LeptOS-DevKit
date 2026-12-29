/* SPDX-License-Identifier: GPL-2.0-only
 * shelf.c - see shelf.h. */
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>
#include "pack.h"
#include "shelf.h"

#define PATH 512

struct sacl_shelf {
    char folder[PATH], cache[PATH];
    struct sacl_pedal *pedals;
};

int sacl_id_good(const char *id)
{
    size_t n = id ? strlen(id) : 0;
    return n && n < SACL_ID && strspn(id, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") == n;
}

struct sacl_shelf *sacl_shelf_new(const char *folder, const char *cache)
{
    struct sacl_shelf *s = calloc(1, sizeof *s);
    if (!s || strlen(folder) > PATH - 100 || (cache && strlen(cache) > PATH - 100)) { free(s); return 0; }
    strcpy(s->folder, folder);
    if (cache) strcpy(s->cache, cache);
    return s;
}

static void drop(struct sacl_pedal *p) { json_free(p->doc); free(p->face); free(p); }

void sacl_shelf_free(struct sacl_shelf *s)
{
    if (!s) return;
    /* The libraries stay loaded: a pedal may be wanted again. */
    for (struct sacl_pedal *p = s->pedals, *n; p; p = n) { n = p->next; drop(p); }
    free(s);
}

/* The library as a file: only what is in the pack, whoever wrote there. */
static const char *put_library(const char *path, const unsigned char *data, size_t size)
{
    char temporary[PATH + 128];
    const char *why;
    size_t have;
    unsigned char *old = file_read(path, size, &have, &why);
    int same = old && have == size && !memcmp(old, data, size);
    free(old);
    if (same) return 0;
    snprintf(temporary, sizeof temporary, "%s.%d", path, (int)getpid());
    unlink(temporary);
    int fd = open(temporary, O_WRONLY | O_CREAT | O_EXCL, 0700);
    if (fd < 0) return "its library cannot be written";
    for (size_t at = 0; at < size;) {
        ssize_t k = write(fd, data + at, size - at);
        if (k <= 0) { close(fd); unlink(temporary); return "its library cannot be written"; }
        at += (size_t)k;
    }
    if (close(fd) != 0 || rename(temporary, path) != 0) { unlink(temporary); return "its library cannot be written"; }
    return 0;
}

static const char *next_folder(const char *f) { f += strcspn(f, ":"); return *f ? f + 1 : f; }

static int parts_there(const struct sacl_effect *f)
{
    if (!f->id || !f->name || !f->create || !f->destroy || !f->set || !f->get || (f->param_count && !f->params) || f->param_count > 256) return 0;
    if (f->ports ? !f->ports->process || !f->ports->ins || !f->ports->outs || f->ports->ins > SACL_MAX_PORTS || f->ports->outs > SACL_MAX_PORTS : !f->process) return 0;
    if (f->send && (!f->send->name || !f->send->file || !f->send->take)) return 0;
    for (uint32_t i = 0; i < f->param_count; i++) {
        const struct sacl_param *p = &f->params[i];
        if (!p->id || !p->name || !(p->min <= p->max)) return 0;
        if (p->flags & SACL_TEXT && (!f->text || !f->text->set || !f->text->get)) return 0;
        if (p->flags & SACL_FILE && (!f->files || !f->files->load || !f->files->install || !f->files->collect || !f->files->unload)) return 0;
        if (p->flags & SACL_SAVE && (!f->files || !f->files->save)) return 0;
    }
    return 1;
}

static const char *load_effect(struct sacl_shelf *s, const struct pack *pedal, const char *id, const struct sacl_effect **out)
{
    char name[PATH + 64];
    const char *why = 0, *library;
    struct pack fx = { 0 };
    struct json *doc = 0;
    unsigned char *b, *so = 0;
    size_t n = 0;
    if (!sacl_id_good(id)) return "an effect's id is not valid";
    snprintf(name, sizeof name, "effects/%s.saclfx", id);
    if ((b = pack_get(pedal, name, &n))) why = pack_from(&fx, b, n);
    else {
        why = "";
        for (const char *f = s->folder; why && *f; f = next_folder(f)) {
            snprintf(name, sizeof name, "%.*s/%s.saclfx", (int)strcspn(f, ":"), f, id);
            why = pack_open(&fx, name);
        }
    }
    if (why) return "an effect it needs is missing or damaged";
    if ((b = pack_get(&fx, "effect.json", &n))) doc = json_read((char *)b, n, &why);
    free(b);
    const struct json *api = json_get(doc, "api");
    if (!json_words(doc, "id") || strcmp(json_words(doc, "id"), id) || !(library = json_words(doc, "library"))) why = "an effect's effect.json is no good";
    else if (!api || api->type != JSON_NUMBER || api->number != SACL_EFFECT_API) why = "an effect is for another version of SACL";
    else if (!(so = pack_get(&fx, library, &n))) why = "an effect's library is missing or damaged";
    else if (s->cache[0]) {
        snprintf(name, sizeof name, "%s/%s-%08lx.so", s->cache, id, crc32(0, so, (uInt)n));
        why = put_library(name, so, n);
    } else snprintf(name, sizeof name, "%s.so", id);
    free(so);
    json_free(doc);
    pack_close(&fx);
    if (why) return why;
    void *lib = dlopen(name, RTLD_NOW | RTLD_LOCAL);
    const struct sacl_effect *(*entry)(void) = 0;
    if (lib) *(void **)&entry = dlsym(lib, "sacl_effect_entry");
    *out = entry ? entry() : 0;
    if (!lib) return "an effect's library does not load";
    if (!*out || (*out)->api != SACL_EFFECT_API || !parts_there(*out) || strcmp((*out)->id, id)) return "an effect's library is no good";
    return 0;
}

static const char *load(struct sacl_shelf *s, const struct pack *pack, struct sacl_pedal *p)
{
    const struct json *c = json_get(p->doc, "chain");
    const char *version = json_words(p->doc, "version"), *why;
    snprintf(p->version, sizeof p->version, "%s", version ? version : "");
    if (!c || c->type != JSON_LIST || !c->child) return "it has no effects";
    for (c = c->child; c; c = c->next, p->effects++) {
        const char *id = json_words(c, "id"), *fx = json_words(c, "effect");
        if (p->effects == SACL_CHAIN) return "it has too many effects";
        if (!sacl_id_good(id) || !fx) return "its chain is no good";
        for (uint32_t i = 0; i < p->effects; i++) if (!strcmp(p->chain[i].id, id)) return "its chain is no good";
        strcpy(p->chain[p->effects].id, id);
        if ((why = load_effect(s, pack, fx, &p->chain[p->effects].fx))) return why;
    }
    const struct sacl_ports *first = p->chain[0].fx->ports, *last = p->chain[p->effects - 1].fx->ports;
    p->ins = first ? first->ins : 1;
    p->outs = last ? last->outs : 1;
    const char *face = json_words(p->doc, "face");
    if (face) p->face = pack_get(pack, face, &p->face_size);
    return 0;
}

static struct json *about(const struct pack *pack)
{
    size_t n;
    unsigned char *b = pack_get(pack, "pedal.json", &n);
    struct json *doc = b ? json_read((char *)b, n, 0) : 0;
    free(b);
    if (doc && !sacl_id_good(json_words(doc, "id"))) { json_free(doc); doc = 0; }
    return doc;
}

struct json *sacl_pack_about(const char *path, const char **why)
{
    struct pack pack;
    if ((*why = pack_open(&pack, path))) return 0;
    struct json *doc = about(&pack);
    pack_close(&pack);
    if (!doc) *why = "it is not a pedal, or damaged";
    return doc;
}

/* Each pack in the folders, until `each` gives 1. */
static void packs(struct sacl_shelf *s, int (*each)(void *user, struct pack *, struct json *doc), void *user)
{
    for (const char *f = s->folder; *f; f = next_folder(f)) {
        char path[PATH + 300];
        const int n = (int)strcspn(f, ":");
        snprintf(path, sizeof path, "%.*s", n, f);
        DIR *d = opendir(path);
        if (!d) continue;
        int done = 0;
        for (struct dirent *e; !done && (e = readdir(d));) {
            const char *dot = strrchr(e->d_name, '.');
            struct pack pack;
            if (!dot || strcmp(dot, ".saclpedal")) continue;
            snprintf(path, sizeof path, "%.*s/%s", n, f, e->d_name);
            if (pack_open(&pack, path)) continue;
            struct json *doc = about(&pack);
            done = doc && each(user, &pack, doc);
            pack_close(&pack);
        }
        closedir(d);
        if (done) return;
    }
}

struct search { struct sacl_shelf *s; const char *id, **why; struct sacl_pedal *found; };

static int is_it(void *user, struct pack *pack, struct json *doc)
{
    struct search *q = user;
    if (strcmp(json_words(doc, "id"), q->id)) { json_free(doc); return 0; }
    if (!(q->found = calloc(1, sizeof *q->found))) { json_free(doc); *q->why = "not enough memory"; return 1; }
    q->found->doc = doc;
    strcpy(q->found->id, q->id);
    if ((*q->why = load(q->s, pack, q->found))) { drop(q->found); q->found = 0; }
    return 1;
}

const struct sacl_pedal *sacl_shelf_find(struct sacl_shelf *s, const char *id, const char **why)
{
    struct search q = { s, id, why, 0 };
    for (struct sacl_pedal *p = s->pedals; p; p = p->next) if (!strcmp(p->id, id)) return p;
    *why = "it is not installed";
    if (!sacl_id_good(id)) return 0;
    packs(s, is_it, &q);
    if (q.found) { q.found->next = s->pedals; s->pedals = q.found; }
    return q.found;
}

#define EACH_MOST 256
struct each { void (*tell)(void *, const char *, const struct json *); void *user; int count; char id[EACH_MOST][SACL_ID]; };

static int one(void *user, struct pack *pack, struct json *doc)
{
    struct each *e = user;
    const char *id = json_words(doc, "id");
    int known = 0;
    (void)pack;
    for (int i = 0; i < e->count; i++) known |= !strcmp(e->id[i], id);
    if (!known && e->count < EACH_MOST) { strcpy(e->id[e->count++], id); e->tell(e->user, id, doc); }
    json_free(doc);
    return 0;
}

void sacl_shelf_each(struct sacl_shelf *s, void (*tell)(void *, const char *, const struct json *), void *user)
{
    struct each *e = calloc(1, sizeof *e);
    if (!e) return;
    e->tell = tell;
    e->user = user;
    packs(s, one, e);
    free(e);
}
