/*
 * lept2d.h - liblept2d.so: two-dimensional vector drawing (docs/lept2d.md).
 *
 * Paths of lines and curves, filled and stroked with smooth edges, clipped
 * by other paths; images and text through any transform; colours and
 * gradients with transparency. What the office apps draw their pages with.
 *
 *   L2dSurface *s = l2d_surface_new(400, 300);
 *   L2dCanvas *c = l2d_canvas_new(s);
 *   L2dPath *p = l2d_path_new();
 *   l2d_path_ellipse(p, 200, 150, 80, 50);
 *   L2dPaint red = l2d_color(0xFFCC0000);
 *   l2d_fill(c, p, L2D_NONZERO, &red);
 *
 * Coordinates are doubles: x to the right, y down, a unit is a pixel until
 * a transform says otherwise. A canvas draws into a surface (memory), or
 * hands what is drawn to a device of the caller's (L2dDevice): that is how
 * the same drawing code writes a PDF.
 *
 * One canvas belongs to one thread at a time; fonts may be shared. Large
 * fills are spread over the processors by the library itself; the picture
 * does not depend on how many there are.
 */
#ifndef LEPT2D_H
#define LEPT2D_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Transforms --------------------------------------------------------- */

/* x' = a x + c y + e,  y' = b x + d y + f */
typedef struct { double a, b, c, d, e, f; } L2dMatrix;

L2dMatrix l2d_identity(void);
L2dMatrix l2d_translation(double x, double y);
L2dMatrix l2d_scaling(double x, double y);
L2dMatrix l2d_rotation(double radians);                 /* x towards y: clockwise on the screen */
L2dMatrix l2d_multiply(L2dMatrix first, L2dMatrix then);
int       l2d_invert(L2dMatrix m, L2dMatrix *out);      /* -1: it has no inverse */
void      l2d_apply(L2dMatrix m, double *x, double *y);

/* ---- Paths -------------------------------------------------------------- */

typedef struct L2dPath L2dPath;

L2dPath *l2d_path_new(void);
void     l2d_path_free(L2dPath *p);
void     l2d_path_reset(L2dPath *p);                    /* empty again */
void     l2d_path_move(L2dPath *p, double x, double y); /* begins a figure */
void     l2d_path_line(L2dPath *p, double x, double y);
void     l2d_path_quad(L2dPath *p, double x1, double y1, double x, double y);
void     l2d_path_cubic(L2dPath *p, double x1, double y1, double x2, double y2, double x, double y);
void     l2d_path_close(L2dPath *p);
void     l2d_path_rect(L2dPath *p, double x, double y, double w, double h);
void     l2d_path_ellipse(L2dPath *p, double cx, double cy, double rx, double ry);
void     l2d_path_add(L2dPath *p, const L2dPath *other, const L2dMatrix *m);    /* m NULL: as it is */
int      l2d_path_bounds(const L2dPath *p, double box[4]);      /* x0 y0 x1 y1 of its points; 0: empty */
int      l2d_path_error(const L2dPath *p);              /* 1: memory ran out, some of it is missing */

/* Its parts, for a device: `points` has the 1 (move, line), 2 (quad) or 3
   (cubic) points of a part, 0 for a close. */
enum { L2D_MOVE, L2D_LINE, L2D_QUAD, L2D_CUBIC, L2D_CLOSE };
void     l2d_path_walk(const L2dPath *p, void (*part)(void *data, int op, const double *points), void *data);

/* ---- Pixels ------------------------------------------------------------- */

/* 0xAARRGGBB with the colours multiplied by alpha (premultiplied). A gfx
   window's pixels can be drawn to as well (l2d_surface_wrap): it does not
   look at the top byte; fill it first. stride: pixels from one row to the
   next. */
typedef struct {
    int width, height, stride;
    uint32_t *pixels;
    int owned;                          /* freed with the surface */
} L2dSurface;

L2dSurface *l2d_surface_new(int width, int height);     /* transparent; NULL: too big, no memory */
L2dSurface *l2d_surface_wrap(uint32_t *pixels, int width, int height, int stride);
L2dSurface *l2d_surface_from_rgba(const uint8_t *rgba, int width, int height);  /* (libimage's pixels) */
void        l2d_surface_to_rgba(const L2dSurface *s, uint8_t *rgba);
void        l2d_surface_fill(L2dSurface *s, uint32_t argb);     /* (argb: not premultiplied) */
void        l2d_surface_free(L2dSurface *s);

/* ---- What to draw with --------------------------------------------------- */

typedef struct { double at; uint32_t argb; } L2dStop;   /* at: 0 to 1, rising */

enum { L2D_COLOR, L2D_LINEAR, L2D_RADIAL };
typedef struct {
    int kind;
    uint32_t argb;                      /* L2D_COLOR: 0xAARRGGBB, not premultiplied */
    double x0, y0, x1, y1;              /* LINEAR: from, to. RADIAL: x0 y0 the centre */
    double radius;
    const L2dStop *stops;               /* the caller's: kept as long as it is used */
    int nstops;
} L2dPaint;

L2dPaint l2d_color(uint32_t argb);

enum { L2D_BUTT, L2D_ROUND_CAP, L2D_SQUARE };
enum { L2D_MITER, L2D_ROUND_JOIN, L2D_BEVEL };
typedef struct {
    double width;                       /* 0: as thin as can be seen */
    int cap, join;
    double miter_limit;                 /* 0: 10 */
    double dash[8];                     /* on, off, on...; ndash 0: a whole line */
    int ndash;
    double dash_phase;
} L2dStroke;

/* ---- Fonts --------------------------------------------------------------- */

typedef struct L2dFont L2dFont;

/* A TrueType, OpenType or Type 1 font (`index`: of a collection). The
   memory of l2d_font_memory is the caller's, and stays until the font is
   freed. NULL: not a font with outlines. */
L2dFont *l2d_font_open(const char *path, int index);
L2dFont *l2d_font_memory(const void *data, size_t size, int index);
L2dFont *l2d_font_ref(L2dFont *f);
void     l2d_font_free(L2dFont *f);

typedef struct {                        /* for a size of 1 */
    double ascent, descent, line_gap;   /* above the baseline, below it, both positive */
    double underline, underline_width;  /* the line's middle, below the baseline */
    double x_height, cap_height;        /* 0: the font does not say */
} L2dFontMetrics;
void        l2d_font_metrics(const L2dFont *f, L2dFontMetrics *m);
const char *l2d_font_family(const L2dFont *f);
int         l2d_font_bold(const L2dFont *f);
int         l2d_font_italic(const L2dFont *f);
int         l2d_font_glyph(L2dFont *f, uint32_t ch);            /* 0: it has none */
double      l2d_font_advance(L2dFont *f, int glyph);            /* for a size of 1 */
double      l2d_font_kerning(L2dFont *f, int left, int right);  /* the same */
int         l2d_font_outline(L2dFont *f, int glyph, L2dPath *out);  /* size 1, baseline at 0; -1: no outline */
/* The font file's bytes (a PDF takes the font along). */
const uint8_t *l2d_font_data(L2dFont *f, size_t *size);
double      l2d_text_width(L2dFont *f, double size, const char *utf8);

typedef struct {
    int glyph;
    uint32_t ch;                        /* the character it stands for, 0: none of its own */
    double x, y;                        /* where its baseline starts */
} L2dGlyph;

/* ---- The canvas ---------------------------------------------------------- */

enum { L2D_NONZERO, L2D_EVENODD };
enum { L2D_NORMAL, L2D_MULTIPLY, L2D_SCREEN, L2D_DARKEN, L2D_LIGHTEN };

typedef struct L2dCanvas L2dCanvas;

/* Somewhere else to draw: each call gets what was drawn and the state.
   A function may be NULL. */
typedef struct { L2dMatrix matrix; double alpha; int blend; } L2dState;
typedef struct {
    void (*save)(void *data);
    void (*restore)(void *data);
    void (*clip)(void *data, const L2dState *st, const L2dPath *p, int rule);
    void (*fill)(void *data, const L2dState *st, const L2dPath *p, int rule, const L2dPaint *paint);
    void (*stroke)(void *data, const L2dState *st, const L2dPath *p, const L2dStroke *how, const L2dPaint *paint);
    void (*image)(void *data, const L2dState *st, const L2dSurface *s, double x, double y, double w, double h);
    void (*glyphs)(void *data, const L2dState *st, L2dFont *f, double size, const L2dGlyph *g, int n,
                   const L2dPaint *paint);
    void (*link)(void *data, const L2dState *st, double x, double y, double w, double h, const char *uri);
    void (*free)(void *data);
} L2dDevice;

L2dCanvas *l2d_canvas_new(L2dSurface *s);               /* the surface stays the caller's */
L2dCanvas *l2d_canvas_device(const L2dDevice *dev, void *data);
void       l2d_canvas_free(L2dCanvas *c);

void l2d_save(L2dCanvas *c);                            /* transform, clip, alpha, blend mode */
void l2d_restore(L2dCanvas *c);
void l2d_transform(L2dCanvas *c, L2dMatrix m);          /* before what is set already */
void l2d_translate(L2dCanvas *c, double x, double y);
void l2d_scale(L2dCanvas *c, double x, double y);
void l2d_rotate(L2dCanvas *c, double radians);
L2dMatrix l2d_matrix(const L2dCanvas *c);
void l2d_set_alpha(L2dCanvas *c, double alpha);         /* of everything drawn from now on */
void l2d_set_blend(L2dCanvas *c, int mode);
void l2d_clip(L2dCanvas *c, const L2dPath *p, int rule);        /* to what is in both */
void l2d_clip_rect(L2dCanvas *c, double x, double y, double w, double h);

void l2d_fill(L2dCanvas *c, const L2dPath *p, int rule, const L2dPaint *paint);
void l2d_stroke(L2dCanvas *c, const L2dPath *p, const L2dStroke *how, const L2dPaint *paint);
void l2d_fill_rect(L2dCanvas *c, double x, double y, double w, double h, uint32_t argb);
void l2d_line(L2dCanvas *c, double x0, double y0, double x1, double y1, double width, uint32_t argb);
void l2d_image(L2dCanvas *c, const L2dSurface *s, double x, double y, double w, double h);
void l2d_glyphs(L2dCanvas *c, L2dFont *f, double size, const L2dGlyph *g, int n, const L2dPaint *paint);
/* A line of text from x, its baseline at y; returns its width. */
double l2d_text(L2dCanvas *c, L2dFont *f, double size, double x, double y, const char *utf8, uint32_t argb);
/* An area that leads somewhere (a PDF keeps it; a surface shows nothing). */
void l2d_link(L2dCanvas *c, double x, double y, double w, double h, const char *uri);

/* The threads large fills use: n, or 0 for one a processor (at most 8). */
void l2d_set_threads(int n);

#ifdef __cplusplus
}
#endif
#endif
