/* engine.c - see engine.h. */
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <mupdf/pdf.h>
#include "engine.h"

#define STORE      (48u << 20)      /* what MuPDF may keep: fonts, images */
#define LISTS_MAX  4                /* pages read, kept to draw from */
#define STACK      (1024 * 1024)
#define DEPTH_MAX  32               /* of the contents */

fz_matrix page_matrix(float w, float h, int scale, int turn)
{
    float s = (float)scale / 1000;
    fz_matrix m = fz_concat(fz_scale(s, s), fz_rotate((float)(90 * (turn & 3))));
    fz_rect box = fz_transform_rect(fz_make_rect(0, 0, w, h), m);
    return fz_concat(m, fz_translate(-box.x0, -box.y0));
}

void page_pixels(float w, float h, int scale, int turn, int *pw, int *ph)
{
    int a = (int)(w * (float)scale / 1000 + 0.5f), b = (int)(h * (float)scale / 1000 + 0.5f);
    if (a < 1) a = 1;
    if (b < 1) b = 1;
    *pw = turn & 1 ? b : a;
    *ph = turn & 1 ? a : b;
}

/* ---- MuPDF's locks ------------------------------------------------------- */

static pthread_mutex_t fitz_lock[FZ_LOCK_MAX] = {
    PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER
};
_Static_assert(FZ_LOCK_MAX == 3, "a lock each");
static void take(void *user, int n) { (void)user; pthread_mutex_lock(&fitz_lock[n]); }
static void give(void *user, int n) { (void)user; pthread_mutex_unlock(&fitz_lock[n]); }
static void quiet(void *user, const char *message) { (void)user; (void)message; }

/* ---- What lies ready ------------------------------------------------------ */

static void news(struct engine *e)              /* with the lock */
{
    e->news++;
    if (e->told || !e->wake) return;
    e->told = 1;
    e->wake();
}

static int same(const struct tile_key *a, const struct tile_key *b)
{
    return a->page == b->page && a->scale == b->scale && a->turn == b->turn && a->tx == b->tx && a->ty == b->ty;
}

const struct tile *eng_tile(struct engine *e, const struct tile_key *k)
{
    for (int i = 0; i < TILES_MAX; i++)
        if (e->tile[i].pixels && same(&e->tile[i].key, k)) return &e->tile[i];
    return NULL;
}

struct page_text *eng_text(struct engine *e, int page)
{
    for (int i = 0; i < TEXTS_MAX; i++)
        if (e->text[i].page == page) return &e->text[i];
    return NULL;
}

static void drop_text(fz_context *ctx, struct page_text *t)
{
    if (t->page < 0 || !ctx) return;
    fz_drop_stext_page(ctx, t->text);
    for (int i = 0; i < t->link_count; i++) free(t->links[i].uri);
    free(t->links);
    free(t->hits);
    memset(t, 0, sizeof *t);
    t->page = -1;
}

static int is_wanted(const struct engine *e, const struct tile_key *k)
{
    for (int i = 0; i < e->want_count; i++) if (same(&e->want[i], k)) return 1;
    return 0;
}

static int text_wanted(const struct engine *e, int page)
{
    for (int i = 0; i < e->want_text_count; i++) if (e->want_text[i] == page) return 1;
    return 0;
}

/* ---- The worker's own ------------------------------------------------------ */

struct worker {
    struct engine *e;
    fz_context *ctx;
    fz_document *doc;
    struct { int page; uint32_t used; fz_display_list *list; } kept[LISTS_MAX];
    uint32_t clock;
    fz_quad quads[HITS_MAX];
    int marks[HITS_MAX];
};

static fz_display_list *page_list(struct worker *w, int number)
{
    fz_context *ctx = w->ctx;
    int slot = 0;
    for (int i = 0; i < LISTS_MAX; i++) {
        if (w->kept[i].list && w->kept[i].page == number) { w->kept[i].used = ++w->clock; return w->kept[i].list; }
        if (w->kept[i].used < w->kept[slot].used) slot = i;
    }
    fz_page *page = NULL;
    fz_display_list *list = NULL;
    fz_device *dev = NULL;
    fz_var(page); fz_var(list); fz_var(dev);
    fz_try(ctx) {
        page = fz_load_page(ctx, w->doc, number);
        list = fz_new_display_list(ctx, fz_bound_page(ctx, page));
        dev = fz_new_list_device(ctx, list);
        fz_run_page(ctx, page, dev, fz_identity, &w->e->cookie);
        fz_close_device(ctx, dev);
    } fz_always(ctx) {
        fz_drop_device(ctx, dev);
        fz_drop_page(ctx, page);
    } fz_catch(ctx) {
        fz_drop_display_list(ctx, list);
        fz_rethrow(ctx);
    }
    if (w->e->cookie.abort) {               /* half a page: not for keeping */
        fz_drop_display_list(ctx, list);
        return NULL;
    }
    fz_drop_display_list(ctx, w->kept[slot].list);
    w->kept[slot].list = list;
    w->kept[slot].page = number;
    w->kept[slot].used = ++w->clock;
    return list;
}

/* Up to 1 MiB each: what is on the screen, and some to go back to. */
static int tiles_kept(const struct engine *e)
{
    int n = e->want_count + e->want_count / 4;
    return n < 32 ? 32 : n < TILES_MAX ? n : TILES_MAX;
}

static void draw_tile(struct worker *w, struct tile_key k, float pw, float ph)
{
    struct engine *e = w->e;
    fz_context *ctx = w->ctx;
    int wide, high, failed = 0;
    page_pixels(pw, ph, k.scale, k.turn, &wide, &high);
    fz_irect box = { k.tx * TILE, k.ty * TILE, (k.tx + 1) * TILE, (k.ty + 1) * TILE };
    if (box.x1 > wide) box.x1 = wide;
    if (box.y1 > high) box.y1 = high;
    int tw = box.x1 - box.x0, th = box.y1 - box.y0;
    if (tw < 1 || th < 1) return;
    uint32_t *pixels = malloc((size_t)tw * th * 4);

    fz_pixmap *pix = NULL;
    fz_device *dev = NULL;
    fz_var(pix); fz_var(dev);
    if (pixels) fz_try(ctx) {
        fz_matrix m = page_matrix(pw, ph, k.scale, k.turn);
        fz_display_list *list = page_list(w, k.page);
        if (list) {
            pix = fz_new_pixmap_with_bbox_and_data(ctx, fz_device_bgr(ctx), box, NULL, 1, (unsigned char *)pixels);
            fz_clear_pixmap_with_value(ctx, pix, 0xFF);
            dev = fz_new_draw_device(ctx, fz_identity, pix);
            fz_run_display_list(ctx, list, dev, m, fz_rect_from_irect(box), &e->cookie);
            fz_close_device(ctx, dev);
        }
    } fz_always(ctx) {
        fz_drop_device(ctx, dev);
        fz_drop_pixmap(ctx, pix);
    } fz_catch(ctx) {
        fz_ignore_error(ctx);
        failed = 1;
        for (int i = 0; i < tw * th; i++) pixels[i] = 0xFFFFFF;
    }

    pthread_mutex_lock(&e->lock);
    if (!pixels || (e->cookie.abort && !failed)) {
        free(pixels);
        if (!pixels) e->want_count = 0;             /* no memory: until something is let go */
    } else {
        for (int i = 0; i < tw * th; i++) pixels[i] &= 0xFFFFFF;
        struct tile *empty = NULL, *oldest = NULL, *to;
        int kept = 0;
        for (int i = 0; i < TILES_MAX; i++) {
            struct tile *t = &e->tile[i];
            if (!t->pixels) { empty = t; continue; }
            kept++;
            if (!oldest || t->used < oldest->used) oldest = t;
        }
        to = empty && kept < tiles_kept(e) ? empty : oldest;
        free(to->pixels);
        *to = (struct tile){ k, tw, th, failed, ++e->clock, pixels };
        news(e);
    }
    pthread_mutex_unlock(&e->lock);
}

/* A page's text, from the same list its picture is drawn from. NULL: given up. */
static fz_stext_page *page_words(struct worker *w, int number)
{
    fz_context *ctx = w->ctx;
    fz_stext_options o = { .flags = FZ_STEXT_PRESERVE_WHITESPACE | FZ_STEXT_MEDIABOX_CLIP };
    fz_display_list *list = page_list(w, number);
    fz_stext_page *text = NULL;
    fz_device *dev = NULL;
    fz_var(text); fz_var(dev);
    if (!list) return NULL;
    fz_try(ctx) {
        text = fz_new_stext_page(ctx, fz_bound_display_list(ctx, list));
        dev = fz_new_stext_device(ctx, text, &o);
        fz_run_display_list(ctx, list, dev, fz_identity, fz_infinite_rect, &w->e->cookie);
        fz_close_device(ctx, dev);
    } fz_always(ctx) {
        fz_drop_device(ctx, dev);
    } fz_catch(ctx) {
        fz_drop_stext_page(ctx, text);
        fz_rethrow(ctx);
    }
    return text;
}

int find_on(fz_context *ctx, fz_stext_page *text, const char *needle, int *mark, fz_quad *quads, int max)
{
    return fz_match_stext_page(ctx, text, needle, mark, quads, max, FZ_SEARCH_IGNORE_CASE | FZ_SEARCH_IGNORE_DIACRITICS);
}

static void read_text(struct worker *w, int number)
{
    struct engine *e = w->e;
    fz_context *ctx = w->ctx;
    struct page_text t = { .page = number };
    fz_page *page = NULL;
    fz_link *links = NULL;
    fz_var(page); fz_var(links); fz_var(t);
    fz_try(ctx) {
        page = fz_load_page(ctx, w->doc, number);
        links = fz_load_links(ctx, page);
        int n = 0;
        for (fz_link *l = links; l; l = l->next) n++;
        t.links = n ? calloc((size_t)n, sizeof *t.links) : NULL;
        for (fz_link *l = links; l && t.links; l = l->next) {
            struct page_link *to = &t.links[t.link_count];
            if (!l->uri) continue;
            to->at = l->rect;
            to->page = -1;
            to->x = to->y = NAN;
            if (fz_is_external_link(ctx, l->uri)) {
                to->uri = strdup(l->uri);
                if (!to->uri) continue;
            } else {
                fz_link_dest d = fz_resolve_link_dest(ctx, w->doc, l->uri);
                to->page = fz_page_number_from_location(ctx, w->doc, d.loc);
                to->x = d.x;
                to->y = d.y;
                if (to->page < 0) continue;
            }
            t.link_count++;
        }
        t.text = page_words(w, number);
    } fz_always(ctx) {
        fz_drop_link(ctx, links);
        fz_drop_page(ctx, page);
    } fz_catch(ctx) {
        fz_ignore_error(ctx);
    }
    pthread_mutex_lock(&e->lock);
    struct page_text *to = NULL;
    for (int i = 0; i < TEXTS_MAX; i++) {
        struct page_text *s = &e->text[i];
        if (s->page < 0) { to = s; break; }
        if (!text_wanted(e, s->page) && (!to || s->used < to->used)) to = s;
    }
    drop_text(ctx, to);                     /* (there are more than are wanted) */
    t.used = ++e->clock;
    *to = t;
    news(e);
    pthread_cond_broadcast(&e->done);
    pthread_mutex_unlock(&e->lock);
}

/* Sizes: from the page's own entries, without loading it. */
static void read_sizes(struct worker *w, int from, int count)
{
    fz_context *ctx = w->ctx;
    struct engine *e = w->e;
    pdf_document *pdf = pdf_specifics(ctx, w->doc);
    struct page_size s[64];
    for (int i = 0; i < count; i++) {
        fz_rect box = fz_make_rect(0, 0, 0, 0);
        fz_var(box);
        fz_try(ctx) {
            fz_matrix m;
            pdf_page_obj_transform(ctx, pdf_lookup_page_obj(ctx, pdf, from + i), &box, &m);
            box = fz_transform_rect(box, m);
        } fz_catch(ctx) {
            fz_ignore_error(ctx);
            box = fz_make_rect(0, 0, 612, 792);
        }
        s[i].w = box.x1 - box.x0;
        s[i].h = box.y1 - box.y0;
        if (!(s[i].w >= 1 && s[i].w <= 20000)) s[i].w = 612;
        if (!(s[i].h >= 1 && s[i].h <= 20000)) s[i].h = 792;
    }
    pthread_mutex_lock(&e->lock);
    for (int i = 0; i < count; i++) e->size[from + i] = s[i];
    e->sized = from + count;
    int last = from + count == e->pages;
    if (from == 0) for (int i = count; i < e->pages; i++) e->size[i] = s[0];    /* a guess */
    if (last || from == 0) news(e);
    pthread_mutex_unlock(&e->lock);
}

static void add_chapters(struct worker *w, const fz_outline *o, int depth, struct chapter **list, int *count, int *room)
{
    fz_context *ctx = w->ctx;
    for (; o && depth < DEPTH_MAX; o = o->next) {
        if (*count == *room) {
            int more = *room ? 2 * *room : 64;
            struct chapter *bigger = realloc(*list, (size_t)more * sizeof *bigger);
            if (!bigger || more > 200000) return;
            *list = bigger;
            *room = more;
        }
        struct chapter *c = &(*list)[*count];
        c->title = strdup(o->title && *o->title ? o->title : "-");
        if (!c->title) return;
        for (char *s = c->title; *s; s++) if ((unsigned char)*s < ' ') *s = ' ';
        c->depth = depth;
        c->open = o->is_open;
        c->page = o->uri && !fz_is_external_link(ctx, o->uri) ? fz_page_number_from_location(ctx, w->doc, o->page) : -1;
        c->y = o->y;
        ++*count;
        add_chapters(w, o->down, depth + 1, list, count, room);
    }
}

static void read_chapters(struct worker *w)
{
    fz_context *ctx = w->ctx;
    struct engine *e = w->e;
    fz_outline *o = NULL;
    struct chapter *list = NULL;
    int count = 0, room = 0;
    fz_var(o); fz_var(list); fz_var(count); fz_var(room);
    fz_try(ctx) {
        o = fz_load_outline(ctx, w->doc);
        add_chapters(w, o, 0, &list, &count, &room);
    } fz_always(ctx) {
        fz_drop_outline(ctx, o);
    } fz_catch(ctx) {
        fz_ignore_error(ctx);
    }
    static const struct { const char *key, *name; } facts[] = {
        { FZ_META_INFO_TITLE, "Title" }, { FZ_META_INFO_AUTHOR, "Author" }, { FZ_META_INFO_SUBJECT, "Subject" },
        { FZ_META_INFO_CREATOR, "Made with" }, { FZ_META_INFO_PRODUCER, "PDF by" },
        { FZ_META_FORMAT, "Format" }, { FZ_META_ENCRYPTION, "Encryption" },
    };
    char *about = calloc(1, 2048);
    for (size_t i = 0, n = 0; about && i < sizeof facts / sizeof *facts; i++) {
        char v[200];
        fz_try(ctx) {
            if (fz_lookup_metadata(ctx, w->doc, facts[i].key, v, sizeof v) > 1 && *v) {
                for (char *s = v; *s; s++) if ((unsigned char)*s < ' ') *s = ' ';
                n += (size_t)snprintf(about + n, 2048 - n, "%s: %s\n", facts[i].name, v);
            }
        } fz_catch(ctx) fz_ignore_error(ctx);
    }
    pthread_mutex_lock(&e->lock);
    e->chapters = list;
    e->chapter_count = count;
    e->about = about;
    e->chapters_read = 1;
    news(e);
    pthread_mutex_unlock(&e->lock);
}

static void search_one(struct worker *w, const char *needle, int number, int step)
{
    struct engine *e = w->e;
    fz_context *ctx = w->ctx;
    fz_quad *quads = w->quads;
    int *marks = w->marks, n = 0;
    fz_stext_page *text = NULL;
    fz_var(n); fz_var(text);
    fz_try(ctx) {
        text = page_words(w, number);
        if (text) n = find_on(ctx, text, needle, marks, quads, HITS_MAX);
    } fz_always(ctx) fz_drop_stext_page(ctx, text);
    fz_catch(ctx) { fz_ignore_error(ctx); n = 0; }
    pthread_mutex_lock(&e->lock);
    if (e->needle && e->search_left && e->search_page == number && !strcmp(e->needle, needle)) {
        if (n > 0) {
            e->found_page = number;
            e->found_count = n;
            memcpy(e->found, quads, (size_t)n * sizeof *quads);
            memcpy(e->found_mark, marks, (size_t)n * sizeof *marks);
            e->search_left = 0;
        } else {
            e->search_page = (number + step + e->pages) % e->pages;
            e->search_left--;
        }
        if (!e->search_left) e->search_serial++;
        news(e);
    }
    pthread_mutex_unlock(&e->lock);
}

/* ---- The worker ------------------------------------------------------------- */

static void fail(struct worker *w, const char *why)
{
    struct engine *e = w->e;
    pthread_mutex_lock(&e->lock);
    snprintf(e->error, sizeof e->error, "%s", why);
    e->state = ENG_FAILED;
    news(e);
    pthread_mutex_unlock(&e->lock);
}

/* Does it say it is a PDF file, near its beginning? -1: it cannot be read. */
static int says_pdf(const char *path)
{
    char head[1025];
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t n = fread(head, 1, sizeof head - 1, f);
    fclose(f);
    for (size_t i = 0; i + 5 <= n; i++) if (!memcmp(head + i, "%PDF-", 5)) return 1;
    return 0;
}

static int open_document(struct worker *w)
{
    struct engine *e = w->e;
    fz_context *ctx = w->ctx;
    int pages = 0;
    fz_var(pages);
    fz_try(ctx) {
        w->doc = (fz_document *)pdf_open_document(ctx, e->path);
        int needs = fz_needs_password(ctx, w->doc);
        while (needs) {
            pthread_mutex_lock(&e->lock);
            e->state = ENG_PASSWORD;
            news(e);
            while (!e->password && !e->quit) pthread_cond_wait(&e->work, &e->lock);
            char *p = e->password;
            e->password = NULL;
            e->state = ENG_OPENING;
            int quit = e->quit;
            pthread_mutex_unlock(&e->lock);
            if (!quit) needs = !fz_authenticate_password(ctx, w->doc, p);
            if (p) { memset(p, 0, strlen(p)); free(p); }
            if (quit) fz_throw(ctx, FZ_ERROR_ABORT, "closed");
            e->wrong = 1;
        }
        pages = fz_count_pages(ctx, w->doc);
        if (pages < 1) fz_throw(ctx, FZ_ERROR_FORMAT, "it has no pages");
    } fz_catch(ctx) {
        char why[200];
        int says = says_pdf(e->path);
        snprintf(why, sizeof why, "%s%s", says < 0 ? "" : says ? "it is damaged: " : "it is not a PDF file",
                 says < 0 ? strerror(errno) : says ? fz_caught_message(ctx) : "");
        fz_ignore_error(ctx);
        fail(w, why);
        return 0;
    }
    struct page_size *size = calloc((size_t)pages, sizeof *size);
    if (!size) { fail(w, "not enough memory"); return 0; }
    pthread_mutex_lock(&e->lock);
    e->size = size;
    e->pages = pages;
    pthread_mutex_unlock(&e->lock);
    /* The first few hundred now: most documents then never move again. */
    for (int at = 0; at < pages && at < 256; at += 64) read_sizes(w, at, pages - at < 64 ? pages - at : 64);
    pthread_mutex_lock(&e->lock);
    e->state = ENG_READY;
    news(e);
    pthread_mutex_unlock(&e->lock);
    return 1;
}

/* What to do next, the most awaited first. */
static void work(struct worker *w)
{
    struct engine *e = w->e;
    pthread_mutex_lock(&e->lock);
    while (!e->quit) {
        int text = -1, i;
        struct tile_key k = { .page = -1 };
        for (i = 0; i < e->want_count && k.page < 0; i++)
            if (!eng_tile(e, &e->want[i])) k = e->want[i];
        for (i = 0; i < e->want_text_count && text < 0; i++)
            if (!eng_text(e, e->want_text[i])) text = e->want_text[i];
        memset(&e->cookie, 0, sizeof e->cookie);        /* (not while quitting) */
        if (k.page >= 0) {
            struct page_size s = e->size[k.page];
            e->drawing = k;
            pthread_mutex_unlock(&e->lock);
            draw_tile(w, k, s.w, s.h);
            pthread_mutex_lock(&e->lock);
            e->drawing.page = -1;
        } else if (text >= 0) {
            pthread_mutex_unlock(&e->lock);
            read_text(w, text);
            pthread_mutex_lock(&e->lock);
        } else if (!e->chapters_read) {
            pthread_mutex_unlock(&e->lock);
            read_chapters(w);
            pthread_mutex_lock(&e->lock);
        } else if (e->sized < e->pages) {
            int from = e->sized, n = e->pages - from < 64 ? e->pages - from : 64;
            pthread_mutex_unlock(&e->lock);
            read_sizes(w, from, n);
            pthread_mutex_lock(&e->lock);
        } else if (e->search_left) {
            char *needle = strdup(e->needle);
            int page = e->search_page, step = e->search_step;
            if (!needle) { e->search_left = 0; continue; }
            pthread_mutex_unlock(&e->lock);
            search_one(w, needle, page, step);
            free(needle);
            pthread_mutex_lock(&e->lock);
        } else {
            pthread_cond_wait(&e->work, &e->lock);
        }
    }
    pthread_mutex_unlock(&e->lock);
}

static void free_engine(struct engine *e)
{
    for (int i = 0; i < TILES_MAX; i++) free(e->tile[i].pixels);
    for (int i = 0; i < TEXTS_MAX; i++) drop_text(e->ctx, &e->text[i]);
    for (int i = 0; i < e->chapter_count; i++) free(e->chapters[i].title);
    if (e->password) memset(e->password, 0, strlen(e->password));
    free(e->password);
    free(e->chapters);
    free(e->about);
    free(e->needle);
    free(e->size);
    free(e->path);
    fz_drop_context(e->ctx);
    pthread_mutex_destroy(&e->lock);
    pthread_cond_destroy(&e->work);
    pthread_cond_destroy(&e->done);
    free(e);
}

static void *worker_main(void *arg)
{
    struct engine *e = arg;
    struct worker *w = calloc(1, sizeof *w), none = { .e = e };
    if (w) {
        w->e = e;
        w->ctx = fz_clone_context(e->ctx);
    }
    if (!w || !w->ctx) fail(w ? w : &none, "not enough memory");
    else {
        if (open_document(w)) work(w);
        for (int i = 0; i < LISTS_MAX; i++) fz_drop_display_list(w->ctx, w->kept[i].list);
        fz_drop_document(w->ctx, w->doc);
        fz_drop_context(w->ctx);
    }
    free(w);
    pthread_mutex_lock(&e->lock);
    while (!e->quit) pthread_cond_wait(&e->work, &e->lock);
    pthread_mutex_unlock(&e->lock);
    free_engine(e);
    return NULL;
}

/* ---- For the window's thread -------------------------------------------------- */

struct engine *eng_open(const char *path, void (*wake)(void))
{
    static fz_locks_context locks = { NULL, take, give };
    struct engine *e = calloc(1, sizeof *e);
    pthread_attr_t a;
    pthread_t thread;
    if (!e) return NULL;
    for (int i = 0; i < TEXTS_MAX; i++) e->text[i].page = -1;
    e->drawing.page = e->found_page = -1;
    e->wake = wake;
    e->path = strdup(path);
    e->ctx = fz_new_context(NULL, &locks, STORE);
    pthread_mutex_init(&e->lock, NULL);
    pthread_cond_init(&e->work, NULL);
    pthread_cond_init(&e->done, NULL);
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, STACK);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    if (e->ctx) {
        fz_set_warning_callback(e->ctx, quiet, NULL);
        fz_set_error_callback(e->ctx, quiet, NULL);
    }
    if (!e->path || !e->ctx || pthread_create(&thread, &a, worker_main, e) != 0) {
        free_engine(e);
        e = NULL;
    }
    pthread_attr_destroy(&a);
    return e;
}

void eng_close(struct engine *e)
{
    if (!e) return;
    pthread_mutex_lock(&e->lock);
    e->quit = 1;
    e->wake = NULL;
    e->cookie.abort = 1;
    pthread_cond_broadcast(&e->work);
    pthread_mutex_unlock(&e->lock);
}

void eng_password(struct engine *e, const char *password)
{
    pthread_mutex_lock(&e->lock);
    free(e->password);
    e->password = strdup(password);
    e->state = ENG_OPENING;
    pthread_cond_broadcast(&e->work);
    pthread_mutex_unlock(&e->lock);
}

void eng_want(struct engine *e, const struct tile_key *tiles, int count, const int *texts, int text_count)
{
    pthread_mutex_lock(&e->lock);
    if (count > WANT_TILES) count = WANT_TILES;
    if (text_count > WANT_TEXTS) text_count = WANT_TEXTS;
    memcpy(e->want, tiles, (size_t)count * sizeof *tiles);
    memcpy(e->want_text, texts, (size_t)text_count * sizeof *texts);
    e->want_count = count;
    e->want_text_count = text_count;
    e->clock++;
    int missing = 0;
    for (int i = 0; i < count; i++) {
        struct tile *t = (struct tile *)eng_tile(e, &tiles[i]);
        if (t) t->used = e->clock;
        else missing = 1;
    }
    for (int i = 0; i < text_count; i++) {
        struct page_text *t = eng_text(e, texts[i]);
        if (t) t->used = e->clock;
        else missing = 1;
    }
    if (e->drawing.page >= 0 && !is_wanted(e, &e->drawing)) e->cookie.abort = 1;
    if (missing) { pthread_cond_broadcast(&e->work); }
    pthread_mutex_unlock(&e->lock);
}

struct page_text *eng_text_wait(struct engine *e, int page, int seconds)
{
    struct timespec end;
    struct page_text *t;
    clock_gettime(CLOCK_REALTIME, &end);
    end.tv_sec += seconds;
    e->want_count = 0;                      /* (the next eng_want has them again) */
    if (e->drawing.page >= 0) e->cookie.abort = 1;
    e->want_text[0] = page;
    e->want_text_count = 1;
    pthread_cond_broadcast(&e->work);
    while (!(t = eng_text(e, page)))
        if (pthread_cond_timedwait(&e->done, &e->lock, &end) != 0) return eng_text(e, page);
    return t;
}

void eng_search(struct engine *e, const char *needle, int page, int step)
{
    pthread_mutex_lock(&e->lock);
    char *copy = strdup(needle);
    if (copy) {
        free(e->needle);
        e->needle = copy;
        e->search_page = (page % e->pages + e->pages) % e->pages;
        e->search_step = step < 0 ? -1 : 1;
        e->search_left = e->pages;
        e->found_page = -1;
        e->found_count = 0;
        pthread_cond_broadcast(&e->work);
    }
    pthread_mutex_unlock(&e->lock);
}

void eng_search_stop(struct engine *e)
{
    pthread_mutex_lock(&e->lock);
    e->search_left = 0;
    e->found_page = -1;
    e->found_count = 0;
    pthread_mutex_unlock(&e->lock);
}
