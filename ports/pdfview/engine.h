/*
 * engine.h - a PDF file and the thread that works on it, for pdfview.
 *
 * MuPDF's document belongs to one thread, the worker. The window's thread
 * says what it wants to see (eng_want) and is never kept waiting: what is
 * ready lies in the engine, to be read with the engine locked. A page that
 * takes seconds to draw does not hold up the window, and is given up when
 * nobody looks at it any more.
 */
#ifndef ENGINE_H
#define ENGINE_H

#include <pthread.h>
#include <stdint.h>
#include <mupdf/fitz.h>

#define TILE        512             /* pixels a side: pages are drawn in tiles */
#define TILES_MAX   200             /* kept at most; see tiles_kept() */
#define WANT_TILES  150
#define WANT_TEXTS  8
#define TEXTS_MAX   24
#define HITS_MAX    400             /* marks on one page */

enum eng_state { ENG_OPENING, ENG_PASSWORD, ENG_READY, ENG_FAILED };

struct tile_key { int page, scale, turn, tx, ty; };     /* scale: 1/1000 pixel a point */

struct tile {
    struct tile_key key;
    int w, h, failed;
    uint32_t used;                  /* when last wanted */
    uint32_t *pixels;               /* XRGB; NULL: a free slot */
};

struct page_link {
    fz_rect at;
    int page;                       /* where to, or -1: uri */
    float x, y;                     /* there; NaN: its top */
    char *uri;
};

struct page_text {                  /* a page's words and links */
    int page;                       /* -1: a free slot */
    uint32_t used;
    uint32_t hits_for;              /* the window's: whose hits these are */
    int hit_count;
    fz_quad *hits;
    fz_stext_page *text;            /* NULL: it has none (an error) */
    struct page_link *links;
    int link_count;
};

struct chapter {                    /* a line of the contents */
    char *title;
    int depth, open, page;          /* page -1: goes nowhere */
    float y;
};

struct engine {
    pthread_mutex_t lock;           /* everything below */
    pthread_cond_t work, done;
    void (*wake)(void);             /* called when there is news */
    int told;                       /* ... until the window has looked (it clears this) */
    fz_context *ctx;                /* the window's thread's own */

    char *path;
    char *password;                 /* the answer to ENG_PASSWORD */
    int quit;
    enum eng_state state;
    int wrong;                      /* ENG_PASSWORD: asked before */
    char error[200];
    uint32_t news;                  /* goes up with every change */

    int pages, sized;               /* sizes known so far */
    struct page_size { float w, h; } *size;         /* points */

    struct chapter *chapters;
    int chapter_count, chapters_read;
    char *about;                    /* title, author...: lines of text */

    struct tile tile[TILES_MAX];
    struct page_text text[TEXTS_MAX];
    uint32_t clock;

    struct tile_key want[WANT_TILES];
    int want_count;
    int want_text[WANT_TEXTS], want_text_count;
    struct tile_key drawing;        /* the worker's, now: page -1 none */
    fz_cookie cookie;

    /* Searching: a page after the other, from search_page on. */
    char *needle;
    int search_page, search_step, search_left;      /* left 0: not searching */
    int found_page, found_count;                    /* -1: nothing; hits on it */
    fz_quad found[HITS_MAX];
    int found_mark[HITS_MAX];                       /* 1: a new hit begins here */
    uint32_t search_serial;                         /* goes up when one ends */
};

/* wake is called on the worker's thread. NULL: no memory. */
struct engine *eng_open(const char *path, void (*wake)(void));
/* Never waits: the worker frees it all when it has let go. */
void eng_close(struct engine *e);
void eng_password(struct engine *e, const char *password);
void eng_want(struct engine *e, const struct tile_key *tiles, int count, const int *texts, int text_count);
void eng_search(struct engine *e, const char *needle, int page, int step);
void eng_search_stop(struct engine *e);

/* With the lock. */
const struct tile *eng_tile(struct engine *e, const struct tile_key *k);
struct page_text *eng_text(struct engine *e, int page);
/* The same, waiting for it: up to `seconds`. */
struct page_text *eng_text_wait(struct engine *e, int page, int seconds);

/* What is looked for, on a page: quads, at most max; mark[i] 1: a new hit. */
int find_on(fz_context *ctx, fz_stext_page *text, const char *needle, int *mark, fz_quad *quads, int max);

/* Points of an unturned page of w x h points to pixels of the turned one
   (turn: quarters clockwise); its size in pixels. */
fz_matrix page_matrix(float w, float h, int scale, int turn);
void page_pixels(float w, float h, int scale, int turn, int *pw, int *ph);

#endif
