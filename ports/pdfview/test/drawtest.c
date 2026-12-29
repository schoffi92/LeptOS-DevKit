/*
 * drawtest - pdfview's engine without its window, for the tests.
 *
 *   drawtest FILE SCALE [TURN [PASSWORD]]
 *
 * Opens the file as pdfview does and prints, for each of its first 12 pages:
 * its size, a checksum of its picture, of its text, and its links; then the
 * contents and where "needle" is. Built for LeptOS and for this machine it must
 * print the same. With OUT set: each picture as OUT-N.ppm.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <mupdf/pdf.h>
#include "../engine.h"

const size_t posix_stack_size = 1024 * 1024;

static uint32_t sum(uint32_t h, const void *p, size_t n)
{
    for (const unsigned char *s = p, *e = s + n; s < e; s++) h = (h ^ *s) * 16777619u;
    return h;
}

#define UNTIL(what) do { struct timespec z = { 0, 2000000 }; int left = 20000; \
    for (;;) { pthread_mutex_lock(&e->lock); int ok = !!(what); pthread_mutex_unlock(&e->lock); if (ok) break; \
        if (!left--) { printf("too slow: %s\n", #what); return 1; } nanosleep(&z, NULL); } } while (0)

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    int scale = atoi(argv[2]), turn = argc > 3 ? atoi(argv[3]) : 0;
    struct engine *e = eng_open(argv[1], NULL);
    if (!e) { printf("no engine\n"); return 1; }
    UNTIL(e->state != ENG_OPENING);
    if (e->state == ENG_PASSWORD) {
        printf("locked\n");
        eng_password(e, "wrong");
        UNTIL(e->state != ENG_OPENING);
        printf("wrong one: %s, asked before %d\n", e->state == ENG_PASSWORD ? "locked" : "OPEN", e->wrong);
        if (argc < 5) { eng_close(e); return 0; }
        eng_password(e, argv[4]);
        UNTIL(e->state != ENG_OPENING);
    }
    if (e->state == ENG_FAILED) { printf("failed: %s\n", e->error); eng_close(e); return 0; }
    UNTIL(e->sized == e->pages && e->chapters_read);
    printf("%d pages\n", e->pages);
    fz_document *doc = NULL;
    fz_var(doc);
    fz_try(e->ctx) {
        doc = (fz_document *)pdf_open_document(e->ctx, argv[1]);
        if (argc > 4) fz_authenticate_password(e->ctx, doc, argv[4]);
    } fz_catch(e->ctx) fz_ignore_error(e->ctx);
    for (int p = 0; p < e->pages && p < 12; p++) {
        int w, h, n = 0;
        page_pixels(e->size[p].w, e->size[p].h, scale, turn, &w, &h);
        uint32_t *whole = malloc((size_t)w * h * 4), t = 2166136261u;
        if (!whole) { printf("no memory\n"); return 1; }
        for (int ty = 0; ty * TILE < h; ty++) {
            struct tile_key k[WANT_TILES];
            for (n = 0; n * TILE < w; n++) k[n] = (struct tile_key){ p, scale, turn, n, ty };
            eng_want(e, k, n, &p, 1);
            for (int i = 0; i < n; i++) {
                UNTIL(eng_tile(e, &k[i]));
                pthread_mutex_lock(&e->lock);
                const struct tile *g = eng_tile(e, &k[i]);
                if (g->failed) printf("page %d: a tile failed\n", p + 1);
                for (int y = 0; y < g->h; y++) memcpy(whole + (size_t)(ty * TILE + y) * w + i * TILE, g->pixels + (size_t)y * g->w, (size_t)g->w * 4);
                pthread_mutex_unlock(&e->lock);
            }
        }
        if (doc) {                      /* as MuPDF draws the whole page at once */
            fz_try(e->ctx) {
                fz_page *page = fz_load_page(e->ctx, doc, p);
                fz_irect all = { 0, 0, w, h };
                fz_pixmap *pix = fz_new_pixmap_with_bbox(e->ctx, fz_device_bgr(e->ctx), all, NULL, 1);
                fz_clear_pixmap_with_value(e->ctx, pix, 255);
                fz_device *dev = fz_new_draw_device(e->ctx, page_matrix(e->size[p].w, e->size[p].h, scale, turn), pix);
                fz_run_page(e->ctx, page, dev, fz_identity, NULL);
                fz_close_device(e->ctx, dev);
                fz_drop_device(e->ctx, dev);
                /* (On a page lying on its side a picture may be a pixel off,
                   and shades differ by up to 7: MuPDF scales each part alone.) */
                int differ = 0, most = 0, near = turn & 1;
                for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int c = 0; c < 3; c++) {
                    int v = ((unsigned char *)whole)[(y * w + x) * 4 + c], lo = 255, hi = 0;
                    for (int b = y - near; b <= y + near; b++) for (int a = x - near; a <= x + near; a++) {
                        if (a < 0 || b < 0 || a >= w || b >= h) continue;
                        int o = pix->samples[(b * w + a) * 4 + c];
                        if (o < lo) lo = o;
                        if (o > hi) hi = o;
                    }
                    int d = v < lo ? lo - v : v > hi ? v - hi : 0;
                    differ += d > (near ? 48 : 2);
                    if (d > most) most = d;
                }
                if (differ) printf("page %d: %d values DIFFER from the page drawn whole, by %d at most\n", p + 1, differ, most);
                fz_drop_pixmap(e->ctx, pix);
                fz_drop_page(e->ctx, page);
            } fz_catch(e->ctx) fz_ignore_error(e->ctx);
        }
        UNTIL(eng_text(e, p));
        pthread_mutex_lock(&e->lock);
        struct page_text *pt = eng_text(e, p);
        int letters = 0;
        for (fz_stext_block *b = pt->text ? pt->text->first_block : NULL; b; b = b->next)
            for (fz_stext_line *l = b->type == FZ_STEXT_BLOCK_TEXT ? b->u.t.first_line : NULL; l; l = l->next)
                for (fz_stext_char *c = l->first_char; c; c = c->next) { t = sum(t, &c->c, sizeof c->c); letters++; }
        printf("page %d: %g x %g, %d x %d, picture %08x, %d letters %08x\n", p + 1, e->size[p].w, e->size[p].h, w, h,
               sum(2166136261u, whole, (size_t)w * h * 4), letters, t);
        for (int i = 0; i < pt->link_count; i++)
            printf("   link %.0f,%.0f to %d %.0f %s\n", pt->links[i].at.x0, pt->links[i].at.y0, pt->links[i].page + 1,
                   isnan(pt->links[i].y) ? -1 : pt->links[i].y, pt->links[i].uri ? pt->links[i].uri : "");
        pthread_mutex_unlock(&e->lock);
        if (getenv("OUT")) {
            char name[300];
            snprintf(name, sizeof name, "%s-%d.ppm", getenv("OUT"), p + 1);
            FILE *f = fopen(name, "wb");
            fprintf(f, "P6 %d %d 255\n", w, h);
            for (int i = 0; i < w * h; i++) { putc(whole[i] >> 16 & 255, f); putc(whole[i] >> 8 & 255, f); putc(whole[i] & 255, f); }
            fclose(f);
        }
        free(whole);
    }
    for (int i = 0; i < e->chapter_count; i++) printf("contents: %*s%s, page %d\n", 2 * e->chapters[i].depth, "", e->chapters[i].title, e->chapters[i].page + 1);
    for (int from = 0, i = 0; i < 4; i++) {
        uint32_t s = e->search_serial;
        eng_search(e, "needle", from, 1);
        UNTIL(e->search_serial != s);
        printf("needle from page %d: page %d, %d marks\n", from + 1, e->found_page + 1, e->found_count);
        if (e->found_page < 0 || e->found_page + 1 <= from) break;
        from = e->found_page + 1;
        if (from == e->pages) break;
    }
    fz_drop_document(e->ctx, doc);
    eng_close(e);
    struct timespec z = { 0, 50000000 };        /* let it end, for the memory checks */
    nanosleep(&z, NULL);
    return 0;
}
