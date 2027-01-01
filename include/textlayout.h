/*
 * textlayout.h - libtextlayout.so: paragraphs of text (docs/lept2d.md).
 *
 * Text in several fonts, sizes and colours, with pictures between the
 * words, set into lines of a width: broken where Unicode's rules allow
 * (UAX #14), hyphenated, aligned or justified, with tab stops. Then drawn
 * with liblept2d, on the screen or into a PDF; and the way back, from a
 * place to the character, for the mouse and for selections.
 *
 *   TlFonts *fonts = tl_fonts_system();
 *   TlStyle body = { .family = "DejaVu Serif", .size = 12, .color = 0xFF000000 };
 *   TlText *t = tl_new(fonts, &body);
 *   tl_add(t, "Hello, world", NULL);
 *   tl_layout(t, NULL, 300);
 *   tl_draw(t, canvas, 20, 20, 0, -1);
 *
 * Text is UTF-8 and runs left to right; scripts whose letters change shape
 * with their neighbours (Arabic, Devanagari...) are not shaped. Lengths
 * are in the canvas's units.
 */
#ifndef TEXTLAYOUT_H
#define TEXTLAYOUT_H

#include <stddef.h>
#include <stdint.h>

#include "lept2d.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Fonts by name --------------------------------------------------------- */

typedef struct TlFonts TlFonts;

TlFonts *tl_fonts_new(void);                            /* none yet */
TlFonts *tl_fonts_system(void);                         /* those in /usr/share/font, and in the packs' share/font */
int      tl_fonts_add(TlFonts *f, const char *path);    /* a font file, or a directory of them: how many */
void     tl_fonts_free(TlFonts *f);                     /* after the texts that use them */
int      tl_fonts_count(const TlFonts *f);
const char *tl_fonts_family(const TlFonts *f, int i);   /* a family may come several times */

/* The font for a family: that one, or one like it (Arial: DejaVu Sans,
   Times New Roman: DejaVu Serif, Courier New: DejaVu Sans Mono...). *fake:
   what the font lacks and the drawing must make up. The collection's: do
   not free it. NULL: there are no fonts. */
#define TL_FAKE_BOLD   1
#define TL_FAKE_ITALIC 2
L2dFont *tl_fonts_find(TlFonts *f, const char *family, int bold, int italic, int *fake);

/* ---- Styles ------------------------------------------------------------------ */

typedef struct {
    const char *family;                 /* NULL: DejaVu Sans */
    double size;                        /* 0: 12 */
    int bold, italic, underline, strike;
    uint32_t color;                     /* 0xAARRGGBB */
    uint32_t background;                /* 0: none */
    double rise;                        /* above the baseline (superscript), or below it */
    double spacing;                     /* between the letters, more than the font's own */
    const char *lang;                   /* hyphenation: "en", "hu", "de"; NULL: none */
    const char *link;                   /* where it leads */
} TlStyle;

enum { TL_LEFT, TL_RIGHT, TL_CENTER, TL_JUSTIFY };
enum { TL_TAB_LEFT, TL_TAB_RIGHT, TL_TAB_CENTER, TL_TAB_DECIMAL };
typedef struct { double at; int kind; uint32_t leader; } TlTab;     /* leader: fills it ('.'), 0: nothing */

typedef struct {
    int align;
    double left, right, first;          /* indents; first: the first line's, on top of left */
    double line_factor;                 /* of the font's line height; 0: 1 */
    double line_height;                 /* at least this; with line_exact, exactly */
    int line_exact;
    const TlTab *tabs;                  /* rising, from the text's left edge */
    int ntabs;
    double tab_every;                   /* after those; 0: 36 */
    /* Something in the way (a picture the text runs around): asked before
       each line, about `height` high at y, to add to *left and *right what
       the line must keep free there. It may also move *y down, where there
       is room. NULL: nothing is. */
    void (*around)(void *data, double *y, double height, double *left, double *right);
    void *around_data;
} TlFormat;

/* ---- Text --------------------------------------------------------------------- */

typedef struct TlText TlText;

TlText *tl_new(TlFonts *fonts, const TlStyle *style);   /* style: where tl_add gets NULL */
void    tl_free(TlText *t);
/* Add text; '\n' ends a line, '\t' goes to the next tab stop, U+00AD is
   where a word may be divided. The style is copied. */
void    tl_add(TlText *t, const char *utf8, const TlStyle *style);
/* Add a picture (or anything): `above` and `below` the baseline. draw puts
   it at x, y, its top left corner. In the text it is U+FFFC. */
typedef void (*TlDraw)(void *data, L2dCanvas *c, double x, double y, double w, double h);
void    tl_add_object(TlText *t, double width, double above, double below, TlDraw draw, void *data);
const char *tl_string(const TlText *t, size_t *length); /* all of it */
int     tl_error(const TlText *t);                      /* 1: memory ran out */

/* Set it into lines; may be done again with another width. The number of
   lines, at least 1. format NULL: to the left. */
int     tl_layout(TlText *t, const TlFormat *format, double width);

typedef struct {
    size_t start, end;                  /* its bytes in tl_string */
    double x, y, width, height;         /* y from the text's top; width without the spaces at its end */
    double baseline;                    /* from the text's top */
    int hyphen;                         /* a hyphen was added at its end */
} TlLine;
const TlLine *tl_line(const TlText *t, int i);          /* NULL: there is none */
double  tl_height(const TlText *t);
/* The widths it would take: on lines of any length, and of the longest
   part that is not divided (tables). */
void    tl_natural_width(TlText *t, double *most, double *least);

/* Lines first to last (-1: to the end), the first line drawn at y. */
void    tl_draw(const TlText *t, L2dCanvas *c, double x, double y, int first, int last);

/* The place in the text nearest to x, y; and where a place is: the caret. */
size_t  tl_hit(const TlText *t, double x, double y);
void    tl_caret(const TlText *t, size_t offset, double *x, double *y, double *height);
/* The boxes that cover from..to, line by line. */
void    tl_boxes(const TlText *t, size_t from, size_t to,
                 void (*box)(void *data, double x, double y, double w, double h), void *data);
const char *tl_link_at(const TlText *t, double x, double y);    /* or NULL */

/* ---- Parts of it -------------------------------------------------------------- */

/* Where text may be broken: for each byte that begins a character, out[i]
   is 0 (not before it), 1 (may be) or 2 (must be). out: length bytes. */
void    tl_breaks(const char *utf8, size_t length, uint8_t *out);
/* Where a word may be divided: out[i] is 1 if before byte i. 0, or -1: no
   patterns for that language. They are read from /usr/share/hyph, or from
   where tl_hyphen_dir says. */
int     tl_hyphenate(const char *lang, const char *word, size_t length, uint8_t *out);
void    tl_hyphen_dir(const char *path);

#ifdef __cplusplus
}
#endif
#endif
