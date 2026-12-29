/*
 * pdfview - a PDF reader for LeptOS.
 *
 *   pdfview [FILE.pdf [PAGE]]
 *
 * The window is MGF's; MuPDF reads and draws on a thread of its own
 * (engine.h). All pages lie one under the other on a long strip, of which
 * the paper widget shows a part: strip coordinates are pixels, 64-bit ones.
 */
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <pwd.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <gfx.h>
#include <lept/clip.h>
#include <mgf.h>

#include "engine.h"
#include "sys.h"

const size_t posix_stack_size = 1024 * 1024;

#define GAP          12                 /* between pages, and around them */
#define BAR          14                 /* a scroll bar */
#define SCALE_MIN    80                 /* 1/1000 pixel a point: 6 % */
#define SCALE_MAX    16000              /* 1200 % */
#define SCALE_100    1333               /* 96 pixels an inch */
#define PLACES_MAX   60                 /* files whose place is remembered */
#define BACK_MAX     32
#define CONTENTS_MAX 20000
#define QUADS_MAX    1000
#define DESK         0x7A7F87           /* what lies around the pages */

enum fit { FIT_NONE, FIT_WIDTH, FIT_PAGE };

struct spot { int page; double x, y; };                 /* parts of the page: 0..1 */
struct mark { int page; fz_point at; };                 /* points on it */

static MgfWidget *win, *paper, *tree, *side, *bar_find, *edit_find, *edit_page, *label_pages, *label_found, *status;
static MgfMenuItem *item_contents, *item_width, *item_page;

static struct engine *eng;
static uint32_t seen;                   /* eng->news, when last looked at */
static uint32_t seen_search;
static char file[PATH_MAX];             /* open now ("": none) */
static enum eng_state state;
static char trouble[240];

static int pages, sized;
static struct page_size *size;          /* our copy */
static int64_t *top;                    /* pages + 1: where each begins */
static int widest;
static enum fit fit = FIT_WIDTH;
static int scale = SCALE_100, turn;
static int64_t sx, sy;                  /* the strip's point at the paper's corner */
static int got_place, first_page;       /* the place to go to first; -1 none */
static struct spot place;

static struct spot back[BACK_MAX];
static int backs;

static char needle[200];
static uint32_t needle_serial;
static int hit_page = -1, hit_first, hit_count;         /* the hit shown: quads of eng->found */
static int hit_step = 1;

static int selecting, sel_mode, sel_on;
static struct mark sel_a, sel_b;
static int drag;                        /* 0 none, 1 text or link, 2 the paper, 3 / 4 a bar */
static int press_x, press_y, last_x, last_y, clicks, scroll_timer;
static int64_t press_sx, press_sy;
static uint64_t press_time;
static char over[600];                  /* the link under the pointer */
static int over_page = -1;
static fz_rect over_rect;

enum act { OPEN = 1, RELOAD, ABOUT, QUIT, COPY, SELECT, FIND, NEXT, PREVIOUS, BIGGER, SMALLER, FULL, WIDTH, PAGE, RIGHT, LEFT,
           CONTENTS, PAGE_NEXT, PAGE_BACK, FIRST, LAST, GOTO, BACK, FIND_CLOSE };

static void act(enum act a);
static void moved(void);
static void open_path(const char *path, int page);

static uint64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

static void say(const char *text) { mgf_statusbar_message(status, text); }

/* ---- Where things are ------------------------------------------------------- */

static int ready(void) { return eng && state == ENG_READY && pages > 0 && top; }

static void view_size(int *w, int *h)
{
    MgfRect r = mgf_geometry(paper);
    *w = r.w - BAR > 1 ? r.w - BAR : 1;
    *h = r.h > 1 ? r.h : 1;
    if (widest > *w) *h = *h - BAR > 1 ? *h - BAR : 1;
}

static int scale_of(int page)
{
    if (fit == FIT_NONE) return scale;
    MgfRect r = mgf_geometry(paper);
    float w = turn & 1 ? size[page].h : size[page].w, h = turn & 1 ? size[page].w : size[page].h;
    float s = (float)(r.w - BAR - 2 * GAP) * 1000 / w;
    if (fit == FIT_PAGE) s = fminf(s, (float)(r.h - 2 * GAP) * 1000 / h);
    return s < 5 ? 5 : s > SCALE_MAX ? SCALE_MAX : (int)s;
}

static void page_box(int page, int *w, int *h) { page_pixels(size[page].w, size[page].h, scale_of(page), turn, w, h); }

static int page_at(int64_t y)           /* the page there, or the one before the gap */
{
    int a = 0, b = pages - 1;
    while (a < b) {
        int m = a + (b - a + 1) / 2;
        if (top[m] <= y) a = m; else b = m - 1;
    }
    return a;
}

static int64_t page_left(int w)
{
    int vw, vh;
    view_size(&vw, &vh);
    int64_t strip = widest > vw ? widest + 2 * GAP : vw;
    return (strip - w) / 2;
}

static void limits(int64_t *mx, int64_t *my)
{
    int vw, vh;
    view_size(&vw, &vh);
    *mx = widest > vw ? widest + 2 * GAP - vw : 0;
    *my = top[pages] - vh;
    if (*my < 0) *my = 0;
}

static struct spot spot_at(int vx, int vy)
{
    struct spot s;
    int w, h;
    s.page = page_at(sy + vy);
    page_box(s.page, &w, &h);
    s.x = (double)(sx + vx - page_left(w)) / w;
    s.y = (double)(sy + vy - top[s.page]) / h;
    return s;
}

static void scroll_to(int64_t x, int64_t y)
{
    int64_t mx, my;
    limits(&mx, &my);
    sx = x < 0 ? 0 : x > mx ? mx : x;
    sy = y < 0 ? 0 : y > my ? my : y;
    moved();
}

static void put_spot(struct spot s, int vx, int vy)
{
    int w, h;
    if (s.page < 0) s.page = 0;
    if (s.page >= pages) s.page = pages - 1;
    page_box(s.page, &w, &h);
    scroll_to(page_left(w) + (int64_t)(s.x * w) - vx, top[s.page] + (int64_t)(s.y * h) - vy);
}

/* Where every page begins, anew. */
static void lay_strip(void)
{
    int64_t y = GAP;
    widest = 0;
    for (int i = 0; i < pages; i++) {
        int w, h;
        page_box(i, &w, &h);
        top[i] = y;
        y += h + GAP;
        if (w > widest) widest = w;
    }
    top[pages] = y;
}

/* Change how pages are shown, the point at (vx, vy) staying there. */
static void show_as(enum fit f, int sc, int t, int vx, int vy)
{
    if (!ready()) return;
    struct spot s = spot_at(vx, vy);
    if (t != turn) s.x = 0.5, s.y = s.y < 0.3 ? 0 : 0.5;
    fit = f;
    scale = sc < SCALE_MIN ? SCALE_MIN : sc > SCALE_MAX ? SCALE_MAX : sc;
    turn = t & 3;
    lay_strip();
    put_spot(s, vx, vy);
    mgf_menu_item_set_checked(item_width, fit == FIT_WIDTH);
    mgf_menu_item_set_checked(item_page, fit == FIT_PAGE);
    char text[40];
    snprintf(text, sizeof text, "%d %%", (scale_of(s.page) * 100 + SCALE_100 / 2) / SCALE_100);
    say(text);
}

static int current(void)                /* the page being read */
{
    int vw, vh;
    view_size(&vw, &vh);
    int64_t mx, my;
    limits(&mx, &my);
    if (sy >= my && my > 0) return page_at(sy + vh - GAP - 1);
    return page_at(sy + vh / 3);
}

/* The page and the point on it at (vx, vy). 0: beside every page (the nearest). */
static int mark_at(int vx, int vy, struct mark *m)
{
    int w, h;
    int64_t y = sy + vy;
    m->page = page_at(y);
    page_box(m->page, &w, &h);
    int64_t px = sx + vx - page_left(w), py = y - top[m->page];
    fz_matrix back_to = fz_invert_matrix(page_matrix(size[m->page].w, size[m->page].h, scale_of(m->page), turn));
    m->at = fz_transform_point(fz_make_point((float)px, (float)py), back_to);
    return px >= 0 && px < w && py >= 0 && py < h;
}

/* A rectangle of a page's points, in the paper's pixels. */
static MgfRect to_view(int page, fz_rect r)
{
    int w, h;
    page_box(page, &w, &h);
    r = fz_transform_rect(r, page_matrix(size[page].w, size[page].h, scale_of(page), turn));
    fz_irect i = fz_round_rect(r);
    int64_t x = page_left(w) - sx, y = top[page] - sy;
    if (y > 1000000) y = 1000000;
    if (y < -1000000) y = -1000000;
    return (MgfRect){ (int)(x + i.x0), (int)(y + i.y0), i.x1 - i.x0, i.y1 - i.y0 };
}

/* ---- What to have ready -------------------------------------------------------- */

static int add_tiles(struct tile_key *k, int n, int max, int64_t y0, int64_t y1, int x0, int x1)
{
    for (int p = page_at(y0 < 0 ? 0 : y0); p < pages && top[p] < y1; p++) {
        int w, h, sc = scale_of(p);
        page_box(p, &w, &h);
        int64_t a = y0 - top[p], b = y1 - top[p], l = sx + x0 - page_left(w), r = sx + x1 - page_left(w);
        if (a < 0) a = 0;
        if (b > h) b = h;
        if (l < 0) l = 0;
        if (r > w) r = w;
        if (a >= b || l >= r) continue;
        for (int ty = (int)(a / TILE); ty <= (int)((b - 1) / TILE); ty++)
            for (int tx = (int)(l / TILE); tx <= (int)((r - 1) / TILE); tx++) {
                struct tile_key t = { p, sc, turn, tx, ty };
                int have = 0;
                for (int i = 0; i < n && !have; i++) have = !memcmp(&k[i], &t, sizeof t);
                if (!have && n < max) k[n++] = t;
            }
    }
    return n;
}

static void ask(void)
{
    static struct tile_key k[WANT_TILES];
    int vw, vh, n, texts[WANT_TEXTS], nt = 0;
    if (!ready()) return;
    view_size(&vw, &vh);
    n = add_tiles(k, 0, WANT_TILES, sy, sy + vh, 0, vw);
    n = add_tiles(k, n, n + 24 < WANT_TILES ? n + 24 : WANT_TILES, sy + vh, sy + vh + vh / 2, 0, vw);
    n = add_tiles(k, n, n + 12 < WANT_TILES ? n + 12 : WANT_TILES, sy - vh / 4, sy, 0, vw);
    for (int p = page_at(sy); p < pages && top[p] < sy + vh && nt < WANT_TEXTS; p++) texts[nt++] = p;
    eng_want(eng, k, n, texts, nt);
}

static void moved(void)
{
    char s[24];
    ask();
    mgf_update(paper);
    if (!ready() || mgf_focused(edit_page)) return;
    snprintf(s, sizeof s, "%d", current() + 1);
    if (strcmp(s, mgf_text(edit_page))) mgf_set_text(edit_page, s);
}

/* ---- Going somewhere ------------------------------------------------------------- */

static void remember(void)              /* for Back */
{
    if (backs == BACK_MAX) memmove(back, back + 1, sizeof back - sizeof *back), backs--;
    back[backs++] = spot_at(0, 0);
}

/* To a page: its top, or the point (x, y) on it (points; NaN: none). */
static void go_to(int page, float x, float y)
{
    int w, h;
    if (!ready()) return;
    if (page < 0) page = 0;
    if (page >= pages) page = pages - 1;
    page_box(page, &w, &h);
    int64_t to = top[page] - GAP, tx = sx;
    if (!isnan(y) || (turn && !isnan(x))) {
        fz_point p = fz_transform_point(fz_make_point(isnan(x) ? 0 : x, isnan(y) ? 0 : y),
                                        page_matrix(size[page].w, size[page].h, scale_of(page), turn));
        if (p.y > (float)h) p.y = (float)h;
        if (p.y > GAP) to = top[page] + (int64_t)p.y - GAP;
    }
    scroll_to(tx, to);
}

/* Bring a rectangle of a page into view, if it is not. */
static void reveal(int page, fz_rect r)
{
    int vw, vh;
    view_size(&vw, &vh);
    MgfRect v = to_view(page, r);
    int64_t x = sx, y = sy;
    if (v.y < 20 || v.y + v.h > vh - 20) y = sy + v.y - vh / 3;
    if (v.x < 10) x = sx + v.x - 40;
    else if (v.x + v.w > vw - 10) x = sx + v.x + v.w - vw + 40;
    if (x != sx || y != sy) scroll_to(x, y);
    else mgf_update(paper);
}

/* ---- Searching ---------------------------------------------------------------------- */

static void show_hit(void)              /* with the lock */
{
    fz_rect r = fz_empty_rect;
    for (int i = 0; i < hit_count; i++) r = fz_union_rect(r, fz_rect_from_quad(eng->found[hit_first + i]));
    char s[60];
    snprintf(s, sizeof s, "Page %d", hit_page + 1);
    mgf_set_text(label_found, s);
    pthread_mutex_unlock(&eng->lock);           /* (scrolling asks the engine) */
    reveal(hit_page, r);
    pthread_mutex_lock(&eng->lock);
}

/* The hit that begins at or after quad i (step 1), or at or before it. 1: there is one. */
static int take_hit(int i, int step)
{
    for (; i >= 0 && i < eng->found_count; i += step) {
        if (!eng->found_mark[i] && i > 0) continue;
        hit_page = eng->found_page;
        hit_first = i;
        hit_count = 1;
        while (i + hit_count < eng->found_count && !eng->found_mark[i + hit_count]) hit_count++;
        return 1;
    }
    return 0;
}

static void search_from(int page, int step)
{
    hit_page = -1;
    hit_step = step;
    mgf_set_text(label_found, "Searching...");
    eng_search(eng, needle, page, step);
    mgf_update(paper);
}

static void search_new(void)            /* the words changed */
{
    const char *t = mgf_text(edit_find);
    if (!ready() || !strcmp(t, needle)) return;
    snprintf(needle, sizeof needle, "%s", t);
    needle_serial++;
    hit_page = -1;
    if (*needle) search_from(current(), 1);
    else {
        eng_search_stop(eng);
        mgf_set_text(label_found, "");
        mgf_update(paper);
    }
}

static void search_next(int step)
{
    if (!ready()) return;
    if (!mgf_visible(bar_find) || !*needle) {
        mgf_set_visible(bar_find, 1);
        mgf_set_focus(edit_find);
        search_new();
        return;
    }
    pthread_mutex_lock(&eng->lock);
    int found = 0, busy = eng->search_left > 0;
    if (hit_page >= 0) {
        found = take_hit(step > 0 ? hit_first + hit_count : hit_first - 1, step);
        if (found) show_hit();
    }
    pthread_mutex_unlock(&eng->lock);
    if (!found && !busy) search_from((hit_page >= 0 ? hit_page + step : current()), step);
}

static void search_ended(void)          /* with the lock */
{
    if (eng->found_page < 0) {
        mgf_set_text(label_found, "Not found");
        return;
    }
    if (take_hit(hit_step > 0 ? 0 : eng->found_count - 1, hit_step)) show_hit();
}

static void find_close(void)
{
    mgf_set_visible(bar_find, 0);
    mgf_set_text(edit_find, "");
    needle[0] = 0;
    needle_serial++;
    hit_page = -1;
    if (ready()) eng_search_stop(eng);
    mgf_set_text(label_found, "");
    mgf_set_focus(paper);
    mgf_update(paper);
}

/* ---- Selecting text ------------------------------------------------------------------- */

static int before(struct mark a, struct mark b) { return a.page < b.page; }

/* The middle of a page's first and last letter. 0: it has none. */
static int text_ends(fz_stext_page *t, fz_point *first, fz_point *last)
{
    int any = 0;
    for (fz_stext_block *b = t ? t->first_block : NULL; b; b = b->next) {
        if (b->type != FZ_STEXT_BLOCK_TEXT) continue;
        for (fz_stext_line *l = b->u.t.first_line; l; l = l->next)
            for (fz_stext_char *c = l->first_char; c; c = c->next) {
                fz_rect r = fz_rect_from_quad(c->quad);
                fz_point left = { r.x0, (r.y0 + r.y1) / 2 }, right = { r.x1, (r.y0 + r.y1) / 2 };
                if (!any) *first = left;
                *last = right;
                any = 1;
            }
    }
    return any;
}

/* What of a page is selected: from a to b. 0: nothing. */
static int selected_on(int page, fz_stext_page *t, fz_point *a, fz_point *b)
{
    struct mark from = sel_a, to = sel_b;
    if (!sel_on || !t) return 0;
    if (before(to, from)) { struct mark x = from; from = to; to = x; }
    if (page < from.page || page > to.page || !text_ends(t, a, b)) return 0;
    if (page == from.page) *a = from.at;
    if (page == to.page) *b = to.at;
    return 1;
}

/* Whole words or lines, when it began with a double or triple click. */
static void snap(void)
{
    if (sel_mode == FZ_SELECT_CHARS || sel_a.page != sel_b.page) return;
    pthread_mutex_lock(&eng->lock);
    struct page_text *t = eng_text(eng, sel_a.page);
    if (t && t->text) {
        fz_try(eng->ctx) fz_snap_selection(eng->ctx, t->text, &sel_a.at, &sel_b.at, sel_mode);
        fz_catch(eng->ctx) fz_ignore_error(eng->ctx);
    }
    pthread_mutex_unlock(&eng->lock);
}

static void copy_text(void)
{
    char *out = NULL;
    size_t n = 0;
    int cut = 0, slow = 0;
    if (!ready() || !sel_on) { say("Nothing is selected: drag over text first"); return; }
    int a = sel_a.page < sel_b.page ? sel_a.page : sel_b.page, b = sel_a.page + sel_b.page - a;
    pthread_mutex_lock(&eng->lock);
    for (int p = a; p <= b && !cut && !slow; p++) {
        struct page_text *t = eng_text_wait(eng, p, 5);
        fz_point from, to;
        if (!t) { slow = 1; break; }
        if (!selected_on(p, t->text, &from, &to)) continue;
        char *s = NULL;
        fz_var(s);
        fz_try(eng->ctx) s = fz_copy_selection(eng->ctx, t->text, from, to, 0);
        fz_catch(eng->ctx) fz_ignore_error(eng->ctx);
        if (!s) continue;
        size_t len = strlen(s), sep = n > 0 && out[n - 1] != '\n';
        char *more = realloc(out, n + len + sep + 1);
        if (more) {
            out = more;
            if (sep) out[n++] = '\n';
            memcpy(out + n, s, len + 1);
            n += len;
        }
        fz_free(eng->ctx, s);
        cut = n > CLIP_TEXT_MAX;
    }
    pthread_mutex_unlock(&eng->lock);
    ask();
    if (!n) say(slow ? "That page is not read yet: try again" : "There is no text in the selection");
    else {
        size_t took = sys_copy(out, n);
        if (!took) say("The clipboard did not take the text");
        else if (took < n) {
            char t[80];
            snprintf(t, sizeof t, "Copied the first %zu bytes: the clipboard holds no more", took);
            say(t);
        } else say(slow ? "Copied the pages read so far" : "Copied");
    }
    free(out);
}

static void select_page(void)
{
    if (!ready()) return;
    int p = current();
    pthread_mutex_lock(&eng->lock);
    struct page_text *t = eng_text(eng, p);
    sel_on = t && text_ends(t->text, &sel_a.at, &sel_b.at);
    pthread_mutex_unlock(&eng->lock);
    sel_a.page = sel_b.page = p;
    sel_mode = FZ_SELECT_CHARS;
    if (!sel_on) say("There is no text on this page (a scan is only a picture)");
    mgf_update(paper);
}

/* ---- Links ------------------------------------------------------------------------------- */

/* The link at a point: a copy, its uri in buf. 0: none. */
static int link_at(int vx, int vy, struct page_link *out, char *buf, size_t room, int *page)
{
    struct mark m;
    int found = 0;
    if (!ready() || !mark_at(vx, vy, &m)) return 0;
    pthread_mutex_lock(&eng->lock);
    struct page_text *t = eng_text(eng, m.page);
    for (int i = 0; t && i < t->link_count; i++)
        if (fz_is_point_inside_rect(m.at, t->links[i].at)) {
            *out = t->links[i];
            snprintf(buf, room, "%s", out->uri ? out->uri : "");
            for (char *s = buf; *s; s++) if ((unsigned char)*s < ' ' || *s == 0x7F) *s = '?';
            *page = m.page;
            found = 1;
        }
    pthread_mutex_unlock(&eng->lock);
    return found;
}

static void hover(int vx, int vy)
{
    struct page_link l;
    char uri[500], text[600] = "";
    int page = -1;
    if (link_at(vx, vy, &l, uri, sizeof uri, &page)) {
        if (l.page >= 0) snprintf(text, sizeof text, "To page %d", l.page + 1);
        else snprintf(text, sizeof text, "%s", uri);
        over_rect = l.at;
    }
    if (page == over_page && !strcmp(text, over)) return;
    over_page = page;
    snprintf(over, sizeof over, "%s", text);
    say(over);
    mgf_update(paper);
}

static void on_done(MgfWidget *w, void *data) { mgf_dialog_done(mgf_window_of(w), (int)(intptr_t)data); }

/* Start another program, as the desktop does. */
static int launch(const char *app, const char *arg)
{
    extern char **environ;
    char *args[] = { "applaunch", (char *)app, (char *)arg, NULL };
    pid_t pid;
    return posix_spawn(&pid, "/bin/applaunch", NULL, NULL, args, environ) == 0;
}

/* Lead out of the file: only after a look at the address, and only to the web. */
static void open_web(const char *uri)
{
    int web = !strncasecmp(uri, "http://", 7) || !strncasecmp(uri, "https://", 8);
    MgfWidget *d = mgf_dialog(win, "Link", 520, 190);
    if (!d) return;
    MgfWidget *col = mgf_vbox(d);
    mgf_label_set_wrap(mgf_label(col, web ? "This link leads to the web:" : "This link leads out of the document. It is not opened from here:"), 1);
    mgf_label_set_wrap(mgf_label(col, uri), 4);
    mgf_spacer(col);
    MgfWidget *row = mgf_hbox(col), *b;
    mgf_spacer(row);
    if (web) {
        b = mgf_button(row, "&Open in NetSurf");
        mgf_button_set_default(b, 1);
        mgf_on(b, MGF_CLICKED, on_done, (void *)1);
    }
    b = mgf_button(row, "&Copy address");
    mgf_on(b, MGF_CLICKED, on_done, (void *)2);
    b = mgf_button(row, "Cancel");
    mgf_button_set_cancel(b, 1);
    mgf_on(b, MGF_CLICKED, on_done, (void *)0);
    int what = mgf_dialog_run(d);
    mgf_close(d);
    if (what == 2) {
        size_t n = strlen(uri), took = sys_copy(uri, n);
        say(!took ? "The clipboard did not take the address" : took < n ? "The address is too long: only its beginning was copied" : "Copied");
    } else if (what == 1 && !launch("netsurf", uri)) say("NetSurf could not be started");
}

static void follow(int vx, int vy)
{
    struct page_link l;
    static char uri[4000];
    int page;
    if (!link_at(vx, vy, &l, uri, sizeof uri, &page)) return;
    if (l.page >= 0) { remember(); go_to(l.page, l.x, l.y); }
    else open_web(uri);
}

/* ---- The paper ------------------------------------------------------------------------------ */

struct canvas { struct gfx_window *g; int dx, dy, vw, vh; };

static int clip_to(const struct canvas *c, int *x, int *y, int *x1, int *y1)
{
    if (*x < 0) *x = 0;
    if (*y < 0) *y = 0;
    if (*x1 > c->vw) *x1 = c->vw;
    if (*y1 > c->vh) *y1 = c->vh;
    if (*x + c->dx < 0) *x = -c->dx;
    if (*y + c->dy < 0) *y = -c->dy;
    if (*x1 + c->dx > c->g->width) *x1 = c->g->width - c->dx;
    if (*y1 + c->dy > c->g->height) *y1 = c->g->height - c->dy;
    return *x < *x1 && *y < *y1;
}
static uint32_t *spot_of(const struct canvas *c, int x, int y) { return c->g->pixels + (size_t)(y + c->dy) * c->g->width + x + c->dx; }

static void fill(const struct canvas *c, int x, int y, int w, int h, uint32_t color)
{
    int x1 = x + w, y1 = y + h;
    if (!clip_to(c, &x, &y, &x1, &y1)) return;
    for (; y < y1; y++) for (uint32_t *d = spot_of(c, x, y), *end = d + (x1 - x); d < end; d++) *d = color;
}

/* As a marker pen does: white takes the colour, black stays. */
static void tint(const struct canvas *c, MgfRect r, uint32_t color)
{
    int x = r.x, y = r.y, x1 = x + r.w, y1 = y + r.h;
    uint32_t cr = (color >> 16) + 1, cg = (color >> 8 & 255) + 1, cb = (color & 255) + 1;
    if (!clip_to(c, &x, &y, &x1, &y1)) return;
    for (; y < y1; y++)
        for (uint32_t *d = spot_of(c, x, y), *end = d + (x1 - x); d < end; d++)
            *d = ((*d >> 16 & 255) * cr >> 8) << 16 | ((*d >> 8 & 255) * cg >> 8) << 8 | (*d & 255) * cb >> 8;
}

/* A tile that is not drawn yet: from the same page at another size, blurred. */
static void stand_in(const struct canvas *c, int page, int sc, int px, int py, int x, int y, int x1, int y1)
{
    if (!clip_to(c, &x, &y, &x1, &y1)) return;
    for (int i = 0; i < TILES_MAX; i++) {
        const struct tile *t = &eng->tile[i];
        if (!t->pixels || t->failed || t->key.page != page || t->key.turn != turn || t->key.scale == sc) continue;
        int64_t f = ((int64_t)t->key.scale << 16) / sc;             /* their pixels to one of ours */
        int ox = t->key.tx * TILE, oy = t->key.ty * TILE;
        for (int v = y; v < y1; v++) {
            int64_t ty = (((int64_t)(v - py) * f + f / 2) >> 16) - oy;
            if (ty < 0 || ty >= t->h) continue;
            const uint32_t *from = t->pixels + ty * t->w;
            uint32_t *d = spot_of(c, 0, v);
            for (int u = x; u < x1; u++) {
                int64_t tx = (((int64_t)(u - px) * f + f / 2) >> 16) - ox;
                if (tx >= 0 && tx < t->w) d[u] = from[tx];
            }
        }
    }
}

/* With the lock. 1: a tile of it could not be drawn. */
static int paint_page(const struct canvas *c, int p, int px, int py, int w, int h)
{
    int sc = scale_of(p), failed = 0;
    fill(c, px - 1, py - 1, w + 2, h + 2, 0x55595F);
    fill(c, px, py, w, h, 0xFFFFFF);
    int tx0 = px < 0 ? -px / TILE : 0, ty0 = py < 0 ? -py / TILE : 0;
    for (int ty = ty0; ty * TILE < h && py + ty * TILE < c->vh; ty++)
        for (int tx = tx0; tx * TILE < w && px + tx * TILE < c->vw; tx++) {
            struct tile_key k = { p, sc, turn, tx, ty };
            const struct tile *t = eng_tile(eng, &k);
            int x = px + tx * TILE, y = py + ty * TILE, x0 = x, y0 = y;
            int x1 = x + (w - tx * TILE < TILE ? w - tx * TILE : TILE), y1 = y + (h - ty * TILE < TILE ? h - ty * TILE : TILE);
            if (!t) { stand_in(c, p, sc, px, py, x, y, x1, y1); continue; }
            failed |= t->failed;
            if (!clip_to(c, &x, &y, &x1, &y1)) continue;
            for (; y < y1; y++) memcpy(spot_of(c, x, y), t->pixels + (size_t)(y - y0) * t->w + (x - x0), (size_t)(x1 - x) * 4);
        }
    struct page_text *t = eng_text(eng, p);
    if (!t || !t->text) return failed;
    static fz_quad q[QUADS_MAX];
    fz_context *ctx = eng->ctx;
    if (*needle) {                      /* every hit on it */
        if (t->hits_for != needle_serial) {
            int n = 0;
            fz_var(n);
            fz_try(ctx) n = find_on(ctx, t->text, needle, NULL, q, HITS_MAX);
            fz_catch(ctx) { fz_ignore_error(ctx); n = 0; }
            free(t->hits);
            t->hits = n ? malloc((size_t)n * sizeof *q) : NULL;
            t->hit_count = t->hits ? n : 0;
            if (t->hits) memcpy(t->hits, q, (size_t)n * sizeof *q);
            t->hits_for = needle_serial;
        }
        for (int i = 0; i < t->hit_count; i++)
            if (p != hit_page || i < hit_first || i >= hit_first + hit_count) tint(c, to_view(p, fz_rect_from_quad(t->hits[i])), 0xFFF27A);
    }
    if (p == hit_page && eng->found_page == p)
        for (int i = 0; i < hit_count; i++) tint(c, to_view(p, fz_rect_from_quad(eng->found[hit_first + i])), 0xFFB040);
    fz_point a, b;
    if (selected_on(p, t->text, &a, &b)) {
        int n = 0;
        fz_var(n);
        fz_try(ctx) n = fz_highlight_selection(ctx, t->text, a, b, q, QUADS_MAX);
        fz_catch(ctx) { fz_ignore_error(ctx); n = 0; }
        MgfRect last = { 0, 0, 0, 0 };
        for (int i = 0; i < n; i++) {   /* lines that overlap a little: no darker stripe */
            MgfRect r = to_view(p, fz_rect_from_quad(q[i]));
            int over_last = last.y + last.h - r.y;
            if (r.y > last.y && over_last > 0 && over_last < r.h && r.x < last.x + last.w && last.x < r.x + r.w) { r.y += over_last; r.h -= over_last; }
            tint(c, r, 0xA6C8FF);
            last = r;
        }
    }
    if (p == over_page) {
        MgfRect r = to_view(p, over_rect);
        fill(c, r.x, r.y, r.w, 1, 0x3070D0);
        fill(c, r.x, r.y + r.h, r.w, 1, 0x3070D0);
        fill(c, r.x, r.y, 1, r.h, 0x3070D0);
        fill(c, r.x + r.w, r.y, 1, r.h + 1, 0x3070D0);
    }
    return failed;
}

/* A bar's thumb: from *at, *len long, on a track of `track` pixels. */
static void thumb(int64_t all, int seen_part, int64_t pos, int track, int *at, int *len)
{
    int64_t l = all > 0 ? (int64_t)track * seen_part / all : track;
    if (l < 24) l = 24;
    if (l > track) l = track;
    int64_t most = all - seen_part;
    *len = (int)l;
    *at = most > 0 ? (int)((track - l) * (double)pos / (double)most) : 0;
}

static void lines_of(MgfPainter *p, int w, int h, const char *text, uint32_t color)
{
    char line[160];
    int y = h / 2 - 2 * mgf_text_height();
    while (*text) {
        size_t n = strcspn(text, "\n");
        snprintf(line, sizeof line, "%.*s", (int)n, text);
        mgf_paint_text(p, (w - mgf_text_width(line)) / 2, y, line, color);
        y += mgf_text_height() * 3 / 2;
        text += n + (text[n] == '\n');
    }
}

static void paper_paint(MgfWidget *w, MgfPainter *p)
{
    int W = mgf_paint_width(p), H = mgf_paint_height(p), at, len, failed = 0;
    (void)w;
    if (!ready()) {
        mgf_paint_fill(p, 0, 0, W, H, DESK);
        lines_of(p, W, H, !eng ? "Open a PDF file: Ctrl+O" : state == ENG_FAILED ? trouble :
                 state == ENG_PASSWORD ? "This file is locked with a password" : "Opening...", 0xFFFFFF);
        return;
    }
    struct gfx_window scratch;
    struct canvas c;
    view_size(&c.vw, &c.vh);
    if ((c.g = mgf_paint_gfx_begin(p, &scratch, &c.dx, &c.dy))) {
        fill(&c, 0, 0, c.vw, c.vh, DESK);
        pthread_mutex_lock(&eng->lock);
        for (int i = page_at(sy); i < pages && top[i] < sy + c.vh; i++) {
            int pw, ph;
            page_box(i, &pw, &ph);
            failed |= paint_page(&c, i, (int)(page_left(pw) - sx), (int)(top[i] - sy), pw, ph);
        }
        pthread_mutex_unlock(&eng->lock);
        mgf_paint_gfx_end(p);
    }
    uint32_t track = mgf_color(MGF_COLOR_STRIP), knob = mgf_color(MGF_COLOR_DIM);
    mgf_paint_fill(p, c.vw, 0, W - c.vw, H, track);
    thumb(top[pages], c.vh, sy, c.vh, &at, &len);
    mgf_paint_fill(p, c.vw + 3, at + 1, BAR - 6, len - 2, knob);
    if (c.vh < H) {
        mgf_paint_fill(p, 0, c.vh, W, H - c.vh, track);
        thumb(widest + 2 * GAP, c.vw, sx, c.vw, &at, &len);
        mgf_paint_fill(p, at + 1, c.vh + 3, len - 2, BAR - 6, knob);
    }
    if (failed) lines_of(p, c.vw, c.vh, "This page is damaged: it cannot be shown", 0xA02020);
}

static void step_zoom(int up, int vx, int vy)
{
    static const int steps[] = { 80, 125, 167, 250, 333, 500, 667, 833, 1000, 1167, 1333, 1500, 1667, 2000, 2333, 2667,
                                 3333, 4000, 5333, 6667, 8000, 10667, 13333, 16000 };
    int n = sizeof steps / sizeof *steps, s, i;
    if (!ready()) return;
    s = scale_of(spot_at(vx, vy).page);
    if (up) { for (i = 0; i < n - 1 && steps[i] <= s + s / 50; i++) ; }
    else for (i = n - 1; i > 0 && steps[i] >= s - s / 50; i--) ;
    show_as(FIT_NONE, steps[i], turn, vx, vy);
}

static void drag_to(int x, int y)
{
    int vw, vh, at, len;
    int64_t mx, my;
    view_size(&vw, &vh);
    limits(&mx, &my);
    if (drag == 1) {
        if (!selecting && abs(x - press_x) + abs(y - press_y) < 4) return;
        if (!selecting) {
            selecting = 1;
            sel_on = 1;
        }
        int cx = x < 0 ? 0 : x >= vw ? vw - 1 : x, cy = y < 0 ? 0 : y >= vh ? vh - 1 : y;
        mark_at(cx, cy, &sel_b);
        snap();
        mgf_update(paper);
    } else if (drag == 2) scroll_to(press_sx - (x - press_x), press_sy - (y - press_y));
    else if (drag == 3) {
        thumb(top[pages], vh, 0, vh, &at, &len);
        if (vh > len) scroll_to(sx, press_sy + (int64_t)((double)(y - press_y) * (double)my / (vh - len)));
    } else if (drag == 4) {
        thumb(widest + 2 * GAP, vw, 0, vw, &at, &len);
        if (vw > len) scroll_to(press_sx + (int64_t)((double)(x - press_x) * (double)mx / (vw - len)), sy);
    }
}

static void drag_on(void *data)         /* the pointer is held beside the paper */
{
    int vw, vh, dx = 0, dy = 0;
    (void)data;
    if (!selecting || !ready()) return;
    view_size(&vw, &vh);
    if (last_y < 0) dy = last_y; else if (last_y >= vh) dy = last_y - vh + 1;
    if (last_x < 0) dx = last_x; else if (last_x >= vw) dx = last_x - vw + 1;
    if (!dx && !dy) return;
    if (dy > 60) dy = 60;
    if (dy < -60) dy = -60;
    if (dx > 60) dx = 60;
    if (dx < -60) dx = -60;
    scroll_to(sx + dx, sy + dy);
    drag_to(last_x, last_y);
}

static void drag_end(void)
{
    if (scroll_timer) mgf_timer_stop(scroll_timer);
    scroll_timer = 0;
    drag = selecting = 0;
}

static void press(const MgfEvent *ev)
{
    int vw, vh, at, len;
    view_size(&vw, &vh);
    mgf_set_focus(paper);
    if (drag) return;
    press_x = last_x = ev->x;
    press_y = last_y = ev->y;
    if (ev->x >= vw && ev->button == 1) {
        thumb(top[pages], vh, sy, vh, &at, &len);
        if (ev->y < at || ev->y >= at + len) scroll_to(sx, sy + (ev->y < at ? -vh : vh));
        else drag = 3;
    } else if (ev->y >= vh && ev->button == 1) {
        thumb(widest + 2 * GAP, vw, sx, vw, &at, &len);
        if (ev->x < at || ev->x >= at + len) scroll_to(sx + (ev->x < at ? -vw : vw), sy);
        else drag = 4;
    } else if (ev->button == 3) drag = 2;
    else if (ev->button == 1) {
        uint64_t t = now_ms();
        static int cx, cy;
        clicks = t - press_time < 400 && abs(ev->x - cx) + abs(ev->y - cy) < 6 ? clicks % 3 + 1 : 1;
        press_time = t;
        cx = ev->x;
        cy = ev->y;
        drag = 1;
        if (ev->mods & MGF_MOD_SHIFT && sel_on) {               /* up to here */
            selecting = 1;
            drag_to(ev->x, ev->y);
        } else {
            sel_on = 0;
            mark_at(ev->x, ev->y, &sel_a);
            sel_b = sel_a;
            sel_mode = clicks == 2 ? FZ_SELECT_WORDS : clicks == 3 ? FZ_SELECT_LINES : FZ_SELECT_CHARS;
            if (clicks > 1) { sel_on = selecting = 1; snap(); }
        }
        scroll_timer = mgf_timer(40, 1, drag_on, NULL);
        mgf_update(paper);
    }
    press_sx = sx;
    press_sy = sy;
}

static int key(const MgfEvent *ev)
{
    int vw, vh;
    int64_t line = 48;
    view_size(&vw, &vh);
    int64_t much = vh > 80 ? vh - 40 : vh;
    if (!ev->pressed || ev->mods & MGF_MOD_ALT) return 0;
    if (ev->scancode == 0x4E || (ev->mods & MGF_MOD_CTRL && ev->scancode == 0x0D)) { act(BIGGER); return 1; }
    if (ev->scancode == 0x4A || (ev->mods & MGF_MOD_CTRL && ev->scancode == 0x0C)) { act(SMALLER); return 1; }
    if (ev->mods & MGF_MOD_CTRL && !ev->extended) return 0;     /* (the menu's) */
    if (ev->extended || !ev->ch) switch (ev->scancode) {
    case 0x48: scroll_to(sx, sy - line); return 1;
    case 0x50: scroll_to(sx, sy + line); return 1;
    case 0x4B: scroll_to(sx - line, sy); return 1;
    case 0x4D: scroll_to(sx + line, sy); return 1;
    case 0x49:
        if (ev->mods & MGF_MOD_CTRL) go_to(current() - 1, NAN, NAN); else scroll_to(sx, sy - much);
        return 1;
    case 0x51:
        if (ev->mods & MGF_MOD_CTRL) go_to(current() + 1, NAN, NAN); else scroll_to(sx, sy + much);
        return 1;
    case 0x47: remember(); scroll_to(sx, 0); return 1;
    case 0x4F: remember(); scroll_to(sx, top[pages]); return 1;
    }
    switch (ev->ch) {
    case ' ': scroll_to(sx, sy + (ev->mods & MGF_MOD_SHIFT ? -much : much)); return 1;
    case '+': case '=': act(BIGGER); return 1;
    case '-': act(SMALLER); return 1;
    case 'n': go_to(current() + 1, NAN, NAN); return 1;
    case 'p': go_to(current() - 1, NAN, NAN); return 1;
    case '/': mgf_set_visible(bar_find, 1); mgf_set_focus(edit_find); return 1;
    }
    return 0;
}

static int paper_event(MgfWidget *w, const MgfEvent *ev)
{
    (void)w;
    if (!ready()) return ev->type == MGF_EV_PRESS;
    switch (ev->type) {
    case MGF_EV_PRESS: press(ev); return 1;
    case MGF_EV_MOVE:
        last_x = ev->x;
        last_y = ev->y;
        if (drag) drag_to(ev->x, ev->y); else hover(ev->x, ev->y);
        return 1;
    case MGF_EV_RELEASE: {
        int click = drag == 1 && !selecting && ev->button == 1;
        if ((drag == 2) != (ev->button == 3)) return 1;
        drag_end();
        if (click) follow(ev->x, ev->y);
        return 1;
    }
    case MGF_EV_WHEEL:
        if (ev->mods & MGF_MOD_CTRL) step_zoom(ev->wheel < 0, ev->x, ev->y);
        else if (ev->mods & MGF_MOD_SHIFT) scroll_to(sx + ev->wheel * 96, sy);
        else scroll_to(sx, sy + ev->wheel * 96);
        if (selecting) drag_to(last_x, last_y);
        return 1;
    case MGF_EV_LEAVE: if (over_page >= 0) { over_page = -1; over[0] = 0; say(""); mgf_update(paper); } return 1;
    case MGF_EV_KEY: return key(ev);
    }
    return 0;
}

static void paper_layout(MgfWidget *w)  /* a new size */
{
    static int in;
    (void)w;
    if (!ready() || in) return;
    in = 1;
    struct spot s = spot_at(0, 0);
    if (s.y < 0) s.y = 0;
    lay_strip();
    int64_t x = sx;
    put_spot(s, 0, s.y == 0 ? GAP : 0);
    scroll_to(x, sy);
    in = 0;
}

static void paper_init(MgfWidget *w) { mgf_set_flags(w, MGF_FOCUSABLE, 1); }
static const MgfClass paper_class = {
    .name = "paper", .init = paper_init, .paint = paper_paint, .event = paper_event, .layout = paper_layout,
};

/* ---- The place in each file, for the next time ------------------------------------------------- */

static int places_path(char *out, size_t room)
{
    const char *home = getenv("HOME");
    struct passwd *pw;
    if (!home && (pw = getpwuid(getuid()))) home = pw->pw_dir;
    if (!home) return -1;
    snprintf(out, room, "%s/.config", home);
    mkdir(out, 0700);
    snprintf(out, room, "%s/.config/pdfview", home);
    mkdir(out, 0700);
    return (size_t)snprintf(out, room, "%s/.config/pdfview/places", home) < room ? 0 : -1;
}

/* A line: page, y in 1/10000 of it, fit, scale, turn, the file. */
static void place_load(void)
{
    char path[PATH_MAX], line[PATH_MAX + 80];
    got_place = 0;
    if (places_path(path, sizeof path) != 0) return;
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        int p, y, ft, sc, t, n = 0;
        line[strcspn(line, "\n")] = 0;
        if (sscanf(line, "%d %d %d %d %d %n", &p, &y, &ft, &sc, &t, &n) != 5 || !n || strcmp(line + n, file)) continue;
        if (p < 0 || y < 0 || y > 10000 || ft < 0 || ft > 2 || sc < SCALE_MIN || sc > SCALE_MAX) break;
        place = (struct spot){ p, 0, y / 10000.0 };
        fit = (enum fit)ft;
        scale = sc;
        turn = t & 3;
        got_place = 1;
        break;
    }
    fclose(f);
}

static void place_save(void)
{
    char path[PATH_MAX], tmp[PATH_MAX + 8], line[PATH_MAX + 80];
    if (!ready() || strchr(file, '\n') || places_path(path, sizeof path) != 0) return;
    snprintf(tmp, sizeof tmp, "%s.new", path);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    FILE *out = fd >= 0 ? fdopen(fd, "w") : NULL, *in = fopen(path, "r");
    if (!out) { if (fd >= 0) close(fd); if (in) fclose(in); return; }
    struct spot s = spot_at(0, 0);
    int y = s.y < 0 ? 0 : s.y > 1 ? 10000 : (int)(s.y * 10000);
    fprintf(out, "%d %d %d %d %d %s\n", s.page, y, (int)fit, scale, turn, file);
    for (int n = 1; in && n < PLACES_MAX && fgets(line, sizeof line, in); ) {
        int at = 0, a, b, c, d, e;
        line[strcspn(line, "\n")] = 0;
        if (sscanf(line, "%d %d %d %d %d %n", &a, &b, &c, &d, &e, &at) != 5 || !at || !strcmp(line + at, file)) continue;
        fprintf(out, "%s\n", line);
        n++;
    }
    if (in) fclose(in);
    int bad = ferror(out);
    if (fclose(out) == 0 && !bad) rename(tmp, path);
    else unlink(tmp);
}

/* ---- Files ------------------------------------------------------------------------------------------ */

static const char *title_of(const char *path)
{
    static char t[300];
    const char *name = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
    snprintf(t, sizeof t, "%.200s%sPDF Reader", name, *name ? " - " : "");
    return t;
}
static void title(void) { mgf_set_text(win, title_of(file)); }

static void let_go(void)
{
    place_save();
    eng_close(eng);
    eng = NULL;
    drag_end();
    free(size);
    free(top);
    size = NULL;
    top = NULL;
    pages = sized = backs = widest = 0;
    sx = sy = 0;
    seen = seen_search = 0;
    sel_on = 0;
    over_page = hit_page = -1;
    over[0] = 0;
    needle[0] = 0;
    needle_serial++;
    mgf_tree_clear(tree);
    mgf_set_visible(side, 0);
    mgf_menu_item_set_checked(item_contents, 0);
    mgf_menu_item_set_enabled(item_contents, 0);
    mgf_set_text(label_pages, "");
    mgf_set_text(edit_page, "");
    mgf_set_text(label_found, "");
}

static void open_path(const char *path, int page)
{
    char full[PATH_MAX];
    if (!realpath(path, full)) snprintf(full, sizeof full, "%s", path);
    let_go();
    snprintf(file, sizeof file, "%s", full);
    fit = FIT_WIDTH;
    turn = 0;
    scale = SCALE_100;
    first_page = page;
    place_load();
    state = ENG_OPENING;
    say("");
    title();
    struct stat st;
    if (stat(file, &st) == 0 && S_ISDIR(st.st_mode)) {
        state = ENG_FAILED;
        snprintf(trouble, sizeof trouble, "This is a folder, not a PDF file");
    }
    eng = state == ENG_FAILED ? NULL : eng_open(file, sys_poke);
    if (!eng) { file[0] = 0; say(state == ENG_FAILED ? trouble : "Not enough memory"); }
    mgf_set_focus(paper);
    mgf_update(paper);
}

/* The password, or NULL: not now. */
static const char *ask_password(int wrong)
{
    static char out[256];
    MgfWidget *d = mgf_dialog(win, "Password", 420, 150);
    if (!d) return NULL;
    MgfWidget *col = mgf_vbox(d);
    mgf_label_set_wrap(mgf_label(col, wrong ? "That is not the password. Try again:" : "This file is locked. Its password:"), 1);
    MgfWidget *e = mgf_lineedit(col, "");
    mgf_lineedit_set_password(e, 1);
    mgf_lineedit_set_max(e, 127);
    mgf_dialog_buttons(d, col, MGF_OK | MGF_CANCEL);
    mgf_set_focus(e);
    int ok = mgf_dialog_run(d);
    if (ok) snprintf(out, sizeof out, "%s", mgf_text(e));
    mgf_set_text(e, "");
    mgf_close(d);
    return ok ? out : NULL;
}

static void fill_contents(void)         /* with the lock */
{
    MgfTreeItem *at[34] = { NULL };
    int n = eng->chapter_count < CONTENTS_MAX ? eng->chapter_count : CONTENTS_MAX;
    for (int i = 0; i < n; i++) {
        struct chapter *c = &eng->chapters[i];
        at[c->depth + 1] = mgf_tree_add(tree, at[c->depth], c->title);
        mgf_tree_set_data(at[c->depth + 1], (void *)(intptr_t)(i + 1));
    }
    for (MgfTreeItem *t = mgf_tree_first_child(tree, NULL); t; t = mgf_tree_next_sibling(t)) {
        int i = (int)(intptr_t)mgf_tree_data(t) - 1;
        if (eng->chapters[i].open) mgf_tree_expand(tree, t, 1);
    }
    mgf_menu_item_set_enabled(item_contents, n > 0);
}

/* What the worker has done since the last look. */
static void look(void)
{
    static int contents_done;
    static struct engine *of;
    int wrong = 0, news, opened = 0, sizes = 0;
    if (!eng) return;
    if (of != eng) { of = eng; contents_done = 0; }
    pthread_mutex_lock(&eng->lock);
    eng->told = 0;
    news = eng->news != seen;
    seen = eng->news;
    enum eng_state was = state;
    state = eng->state;
    wrong = eng->wrong;
    if (state == ENG_FAILED && was != state)
        snprintf(trouble, sizeof trouble, "This file cannot be shown:\n%s", eng->error);
    if (state == ENG_READY && (sized < eng->sized) && (!sized || eng->sized == eng->pages)) {
        if (!size) {
            pages = eng->pages;
            size = malloc((size_t)pages * sizeof *size);
            top = malloc(((size_t)pages + 1) * sizeof *top);
            opened = 1;
            if (!size || !top) {
                pages = 0;
                state = ENG_FAILED;
                snprintf(trouble, sizeof trouble, "Not enough memory");
            }
        }
        if (pages) memcpy(size, eng->size, (size_t)pages * sizeof *size);
        sized = eng->sized;
        sizes = pages > 0;
    }
    if (state == ENG_READY && eng->chapters_read && !contents_done) {
        contents_done = 1;
        fill_contents();
    }
    pthread_mutex_unlock(&eng->lock);

    if (state == ENG_PASSWORD) {
        const char *p = ask_password(wrong);
        if (p) { eng_password(eng, p); state = ENG_OPENING; }
        else { let_go(); file[0] = 0; title(); }
        mgf_update(paper);
        return;
    }
    if (sizes && opened) {
        char t[32];
        lay_strip();
        snprintf(t, sizeof t, "/ %d", pages);
        mgf_set_text(label_pages, t);
        mgf_menu_item_set_checked(item_width, fit == FIT_WIDTH);
        mgf_menu_item_set_checked(item_page, fit == FIT_PAGE);
        if (first_page > 0) go_to(first_page - 1, NAN, NAN);
        else if (got_place) put_spot(place, 0, place.y == 0 ? GAP : 0);
        else scroll_to(0, 0);
    } else if (sizes) {
        /* (measured by the old strip, laid by the new one) */
        int p = page_at(sy), w, h;
        page_box(p, &w, &h);
        int64_t in = sy - top[p];
        lay_strip();
        scroll_to(sx, top[p] + in);
    }
    if (ready()) {
        pthread_mutex_lock(&eng->lock);
        if (eng->search_serial != seen_search) { seen_search = eng->search_serial; search_ended(); }
        else if (eng->search_left && news) {
            char t[60];
            snprintf(t, sizeof t, "Searching: page %d", eng->search_page + 1);
            mgf_set_text(label_found, t);
        }
        pthread_mutex_unlock(&eng->lock);
    }
    if (news) mgf_update(paper);
}

/* ---- Menus and buttons ----------------------------------------------------------------------------------- */


static void about(void)
{
    char text[2300];
    if (!ready()) return;
    pthread_mutex_lock(&eng->lock);
    int p = current();
    snprintf(text, sizeof text, "%s\n%s%d page%s; this one is %.0f x %.0f mm", file, eng->about ? eng->about : "", pages,
             pages == 1 ? "" : "s", size[p].w * 25.4 / 72, size[p].h * 25.4 / 72);
    pthread_mutex_unlock(&eng->lock);
    MgfWidget *d = mgf_dialog(win, "About this file", 520, 260);
    if (!d) return;
    MgfWidget *col = mgf_vbox(d), *t = mgf_textedit(col, text);
    mgf_textedit_set_readonly(t, 1);
    mgf_set_stretch(t, 1);
    mgf_dialog_buttons(d, col, MGF_OK);
    mgf_dialog_run(d);
    mgf_close(d);
}

static void act(enum act a)
{
    int vw, vh, at = 0;                 /* zoom: which height stays */
    view_size(&vw, &vh);
    if (ready()) {
        int64_t begins = top[current()] - sy;
        at = begins >= 0 && begins < vh ? (int)begins : vh / 3;         /* a page's top, if it is there */
    }
    switch (a) {
    case OPEN: {                        /* (a second file: in a window of its own, whose title can say so) */
        char start[PATH_MAX], path[PATH_MAX];
        snprintf(start, sizeof start, "%s", file);
        if (strrchr(start, '/')) *strrchr(start, '/') = 0;
        if (mgf_open_file(win, "*.pdf", *start ? start : NULL, path, sizeof path) == 0 && !(*file && launch("pdfview", path))) open_path(path, 0);
        return;
    }
    case RELOAD: if (*file) { char same[PATH_MAX]; memcpy(same, file, sizeof same); open_path(same, 0); } return;
    case ABOUT: about(); return;
    case QUIT: mgf_quit(0); return;
    case COPY: copy_text(); return;
    case SELECT: select_page(); return;
    case FIND:
        if (!ready()) return;
        mgf_set_visible(bar_find, 1);
        mgf_set_focus(edit_find);
        return;
    case FIND_CLOSE:
        if (mgf_visible(bar_find)) find_close();
        else if (sel_on) { sel_on = 0; mgf_update(paper); }
        return;
    case NEXT: search_next(1); return;
    case PREVIOUS: search_next(-1); return;
    case BIGGER: step_zoom(1, vw / 2, at); return;
    case SMALLER: step_zoom(0, vw / 2, at); return;
    case FULL: show_as(FIT_NONE, SCALE_100, turn, vw / 2, at); return;
    case WIDTH: show_as(FIT_WIDTH, scale, turn, vw / 2, at); return;
    case PAGE: if (ready()) { int p = current(); show_as(FIT_PAGE, scale, turn, vw / 2, vh / 3); go_to(p, NAN, NAN); } return;
    case RIGHT: show_as(fit, scale, turn + 1, vw / 2, at); return;
    case LEFT: show_as(fit, scale, turn + 3, vw / 2, at); return;
    case CONTENTS:
        if (!mgf_visible(side) && !mgf_tree_first_child(tree, NULL)) say("This file has no contents list");
        else mgf_set_visible(side, !mgf_visible(side));
        mgf_menu_item_set_checked(item_contents, mgf_visible(side));
        mgf_set_focus(mgf_visible(side) ? tree : paper);
        return;
    case PAGE_NEXT: if (ready()) go_to(current() + 1, NAN, NAN); return;
    case PAGE_BACK: if (ready()) go_to(current() - 1, NAN, NAN); return;
    case FIRST: if (ready()) { remember(); go_to(0, NAN, NAN); } return;
    case LAST: if (ready()) { remember(); go_to(pages - 1, NAN, NAN); } return;
    case GOTO: if (ready()) { mgf_set_text(edit_page, ""); mgf_set_focus(edit_page); say("Type a page number, then Enter"); } return;
    case BACK: if (ready() && backs) put_spot(back[--backs], 0, 0); return;
    }
}

static void on_menu(MgfMenuItem *item, void *data) { (void)item; act((enum act)(intptr_t)data); }
static void on_act(MgfWidget *w, void *data) { (void)w; act((enum act)(intptr_t)data); }
static void on_find_change(MgfWidget *w, void *data) { (void)w; (void)data; search_new(); }
static void on_find_enter(MgfWidget *w, void *data) { (void)w; (void)data; search_next(1); }

static void on_page(MgfWidget *w, void *data)
{
    char *end;
    long p = strtol(mgf_text(w), &end, 10);
    (void)data;
    if (!ready()) return;
    mgf_set_focus(paper);
    if (end == mgf_text(w) || p < 1 || p > pages) { say("There is no such page"); moved(); return; }
    say("");
    remember();
    go_to((int)p - 1, NAN, NAN);
}
static void on_page_left(MgfWidget *w, void *data) { (void)w; (void)data; if (ready()) { char s[24]; snprintf(s, sizeof s, "%d", current() + 1); mgf_set_text(edit_page, s); } }

static void on_chapter(MgfWidget *w, void *data)
{
    MgfTreeItem *t = mgf_tree_current(w);
    (void)data;
    int i = t ? (int)(intptr_t)mgf_tree_data(t) - 1 : -1, page = -1;
    float y = NAN;
    if (i < 0 || !ready()) return;
    pthread_mutex_lock(&eng->lock);
    if (i < eng->chapter_count) { page = eng->chapters[i].page; y = eng->chapters[i].y; }
    pthread_mutex_unlock(&eng->lock);
    if (page < 0) return;
    remember();
    go_to(page, NAN, y);
}

static MgfMenuItem *item(MgfMenu *m, const char *text, const char *keys, enum act a)
{
    return mgf_menu_add(m, text, keys, on_menu, (void *)(intptr_t)a);
}

static void button(MgfWidget *bar, const char *text, enum act a)
{
    mgf_on(mgf_toolbar_add(bar, text, NULL, 0, 0), MGF_CLICKED, on_act, (void *)(intptr_t)a);
}

static void build(void)
{
    MgfWidget *bar = mgf_menubar(win);
    MgfMenu *m = mgf_menu_new();
    item(m, "&Open...", "Ctrl+O", OPEN);
    item(m, "&Reload", "F5", RELOAD);
    item(m, "&About this file", NULL, ABOUT);
    mgf_menu_add_separator(m);
    item(m, "&Quit", "Ctrl+Q", QUIT);
    mgf_menubar_add(bar, "&File", m);
    m = mgf_menu_new();
    item(m, "&Copy", "Ctrl+C", COPY);
    item(m, "&Select the page's text", "Ctrl+A", SELECT);
    mgf_menu_add_separator(m);
    item(m, "&Find...", "Ctrl+F", FIND);
    item(m, "Find &next", "F3", NEXT);
    item(m, "Find &previous", "Shift+F3", PREVIOUS);
    mgf_menubar_add(bar, "&Edit", m);
    m = mgf_menu_new();
    item(m, "&Bigger", "+", BIGGER);
    item(m, "&Smaller", "-", SMALLER);
    item(m, "&Actual size", "Ctrl+0", FULL);
    item_width = item(m, "Fit &width", "Ctrl+1", WIDTH);
    item_page = item(m, "Fit &page", "Ctrl+2", PAGE);
    mgf_menu_item_set_checkable(item_width, 1);
    mgf_menu_item_set_checkable(item_page, 1);
    mgf_menu_add_separator(m);
    item(m, "Turn &right", "Ctrl+R", RIGHT);
    item(m, "Turn &left", "Ctrl+L", LEFT);
    mgf_menu_add_separator(m);
    item_contents = item(m, "&Contents", "F9", CONTENTS);
    mgf_menu_item_set_checkable(item_contents, 1);
    mgf_menubar_add(bar, "&View", m);
    m = mgf_menu_new();
    item(m, "&Next page", NULL, PAGE_NEXT);
    item(m, "&Previous page", NULL, PAGE_BACK);
    item(m, "&First page", NULL, FIRST);
    item(m, "&Last page", NULL, LAST);
    item(m, "Pa&ge...", "Ctrl+G", GOTO);
    mgf_menu_add_separator(m);
    item(m, "&Back", "Alt+Left", BACK);
    mgf_menubar_add(bar, "&Go", m);

    bar = mgf_toolbar(win);
    button(bar, "Contents", CONTENTS);
    mgf_toolbar_add_separator(bar);
    button(bar, "<", PAGE_BACK);
    edit_page = mgf_lineedit(bar, "");
    mgf_lineedit_set_max(edit_page, 7);
    mgf_set_size_hint(edit_page, 64, -1);
    mgf_on(edit_page, MGF_ACTIVATED, on_page, NULL);
    mgf_on(edit_page, MGF_FOCUS_OUT, on_page_left, NULL);
    label_pages = mgf_label(bar, "");
    mgf_set_size_hint(label_pages, 70, -1);
    button(bar, ">", PAGE_NEXT);
    mgf_toolbar_add_separator(bar);
    button(bar, "-", SMALLER);
    button(bar, "+", BIGGER);
    button(bar, "Width", WIDTH);
    button(bar, "Page", PAGE);
    mgf_toolbar_add_separator(bar);
    button(bar, "Find", FIND);
    status = mgf_statusbar(win);

    MgfWidget *col = mgf_vbox(win);
    mgf_set_margins(col, 0);
    mgf_set_spacing(col, 0);
    MgfWidget *split = mgf_splitter(col, 0);
    mgf_set_stretch(split, 1);
    side = mgf_vbox(split);
    mgf_set_margins(side, 0);
    tree = mgf_tree(side);
    mgf_set_stretch(tree, 1);
    mgf_on(tree, MGF_CHANGED, on_chapter, NULL);
    paper = mgf_widget_new(split, &paper_class);
    mgf_splitter_set_pos(split, 230);
    mgf_set_visible(side, 0);
    mgf_menu_item_set_enabled(item_contents, 0);

    bar_find = mgf_hbox(col);
    mgf_set_margins(bar_find, 4);
    mgf_label(bar_find, "Find:");
    edit_find = mgf_lineedit(bar_find, "");
    mgf_lineedit_set_max(edit_find, 60);
    mgf_set_stretch(edit_find, 1);
    mgf_on(edit_find, MGF_CHANGED, on_find_change, NULL);
    mgf_on(edit_find, MGF_ACTIVATED, on_find_enter, NULL);
    mgf_on(mgf_button(bar_find, "Previous"), MGF_CLICKED, on_act, (void *)PREVIOUS);
    mgf_on(mgf_button(bar_find, "Next"), MGF_CLICKED, on_act, (void *)NEXT);
    label_found = mgf_label(bar_find, "");
    mgf_set_size_hint(label_found, 180, -1);
    mgf_on(mgf_button(bar_find, "Close"), MGF_CLICKED, on_act, (void *)FIND_CLOSE);
    mgf_set_visible(bar_find, 0);
    mgf_shortcut(win, "Esc", on_act, (void *)FIND_CLOSE);
}

int main(int argc, char **argv)
{
    if (argc > 3 || (argc > 1 && argv[1][0] == '-')) {
        fprintf(stderr, "usage: pdfview [FILE.pdf [PAGE]]\n");
        return 2;
    }
    signal(SIGCHLD, SIG_IGN);           /* (what launch() starts: nobody waits for it) */
    mgf_init(argc, argv);
    if (!(win = mgf_window(title_of(argc > 1 ? argv[1] : ""), 900, 720, MGF_RESIZABLE))) {
        fprintf(stderr, "pdfview: cannot open a window\n");
        return 1;
    }
    build();
    mgf_set_focus(paper);
    if (argc > 1) open_path(argv[1], argc > 2 ? atoi(argv[2]) : 0);
    while (mgf_process(-1) == 0) look();
    place_save();
    return 0;
}
