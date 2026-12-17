#pragma once

/*
 * charset - the characters LeptOS fonts carry, and their order.
 *
 * A font file (.rfn, .rfn2) stores its glyphs as a list; glyph i is the
 * character charset_codepoint(i):
 *
 *   0..94     ASCII 32..126
 *   95..190   Latin-1 Supplement U+00A0..U+00FF  (é ö ü ß ç « » € ...)
 *   191..318  Latin Extended-A   U+0100..U+017F  (ő ű č ł ś ž ...)
 *   319..     a few more: the spacing accents a Hungarian keyboard types
 *             (ˇ ˘ ˛ ˙ ˝), dashes, curly quotes, the bullet, the ellipsis,
 *             the euro sign, and U+FFFD for "not a character"
 *
 * The first 95 are what fonts held before, so an old ASCII-only font file
 * (count 95) is still read correctly: it just has no glyph for the rest,
 * and text drawn in it shows '?' there. Shared by the user libraries and
 * the build-host font tools.
 */
#include <stdint.h>

static const uint16_t charset_more[] = {
    0x02C6, 0x02C7, 0x02D8, 0x02D9, 0x02DA, 0x02DB, 0x02DC, 0x02DD,     /* ˆ ˇ ˘ ˙ ˚ ˛ ˜ ˝ */
    0x2013, 0x2014, 0x2018, 0x2019, 0x201A, 0x201C, 0x201D, 0x201E,     /* – — ‘ ’ ‚ “ ” „ */
    0x2022, 0x2026, 0x2039, 0x203A, 0x20AC, 0x2122, 0xFFFD,             /* • … ‹ › € ™ � */
};

#define CHARSET_ASCII   95
#define CHARSET_LATIN1  (CHARSET_ASCII + 96)            /* end of U+00A0..U+00FF */
#define CHARSET_LATINA  (CHARSET_LATIN1 + 128)          /* end of U+0100..U+017F */
#define CHARSET_COUNT   (CHARSET_LATINA + (int)(sizeof charset_more / sizeof charset_more[0]))
#define CHARSET_MAX     342                             /* = CHARSET_COUNT, for array sizes */

/* The character glyph i stands for. */
static inline uint32_t charset_codepoint(int i)
{
    if (i < CHARSET_ASCII)  return 32 + (uint32_t)i;
    if (i < CHARSET_LATIN1) return 0xA0 + (uint32_t)(i - CHARSET_ASCII);
    if (i < CHARSET_LATINA) return 0x100 + (uint32_t)(i - CHARSET_LATIN1);
    return charset_more[i - CHARSET_LATINA];
}

/* The glyph index of character cp, or -1 if fonts do not carry it. */
static inline int charset_index(uint32_t cp)
{
    if (cp >= 32 && cp <= 126)    return (int)cp - 32;
    if (cp >= 0xA0 && cp <= 0xFF) return CHARSET_ASCII + (int)(cp - 0xA0);
    if (cp >= 0x100 && cp <= 0x17F) return CHARSET_LATIN1 + (int)(cp - 0x100);
    int lo = 0, hi = (int)(sizeof charset_more / sizeof charset_more[0]) - 1;
    while (lo <= hi) {                          /* charset_more is sorted */
        int mid = (lo + hi) / 2;
        if (charset_more[mid] == cp) return CHARSET_LATINA + mid;
        if (charset_more[mid] < cp) lo = mid + 1; else hi = mid - 1;
    }
    return -1;
}

_Static_assert(CHARSET_COUNT == CHARSET_MAX, "CHARSET_MAX must match the list");
