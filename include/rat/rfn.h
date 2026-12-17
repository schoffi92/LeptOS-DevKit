#pragma once

/*
 * rfn - RatFont: a fixed-cell bitmap font stored as a file.
 *
 * LeptOS's compiled-in font4x8 is baked into every binary. A .rfn file is the
 * same kind of data on disk, so fonts can live in /usr/share/font and be
 * listed, previewed and chosen at run time instead of fixed at build time.
 *
 * Layout: this header, then `count` glyphs: glyph i is the character
 * charset_codepoint(i) (rat/charset.h) -- for the first 95, ASCII 32..126,
 * so `first` is always 32. Each glyph is `height` rows; each row is
 * bytes_per_row = (width + 7) / 8 bytes, most-significant bit = leftmost pixel.
 * Everything little-endian (host and target are both x86).
 */

#include <stdint.h>
#include <rat/charset.h>

#define RFN_MAGIC0 'R'
#define RFN_MAGIC1 'F'
#define RFN_MAGIC2 'N'
#define RFN_MAGIC3 '1'

#define RFN_MAX_WIDTH   8       /* one byte per row, for now */
#define RFN_MAX_HEIGHT  16
#define RFN_MAX_GLYPHS  CHARSET_MAX /* rat/charset.h's characters, in its order */

struct rfn_header {
    char     magic[4];          /* 'R','F','N','1' */
    uint16_t width;             /* cell width in pixels  (1..RFN_MAX_WIDTH) */
    uint16_t height;            /* cell height in pixels (1..RFN_MAX_HEIGHT) */
    uint16_t first;             /* first codepoint (32 = space) */
    uint16_t count;            /* number of glyphs (<= RFN_MAX_GLYPHS) */
};

static inline int rfn_bytes_per_row(int width) { return (width + 7) / 8; }

/*
 * RFN2: a baked *grayscale* font -- the result of rasterizing a proportional
 * (TrueType) font at one size. The rasterizer (lib/ttf.c) needs floating point
 * and a heap, so it is POSIX-only; writing the result as RFN2 lets a program
 * with neither (the native terminal) load and draw it. Layout: this header,
 * then `count` glyph records, then `cov_bytes` of 8-bit coverage they index.
 */
#define RFN2_MAGIC3 '2'                     /* magic 'R','F','N','2' */

struct rfn2_header {
    char     magic[4];
    uint16_t first;                         /* first codepoint */
    uint16_t count;                         /* glyph records that follow */
    uint16_t ascent;                        /* top of line to baseline, px */
    uint16_t line_height;                   /* full line height, px */
    uint32_t cov_bytes;                     /* coverage bytes after the table */
};

struct rfn2_glyph {
    uint16_t off;                           /* start in the coverage blob */
    uint8_t  w, h;                          /* coverage bitmap size */
    int8_t   xoff, yoff;                    /* top-left from pen / baseline */
    uint8_t  advance;                       /* pen advance, px */
    uint8_t  pad;
};
