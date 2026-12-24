#pragma once

/*
 * utf8.h - UTF-8, the text encoding of LeptOS: every string a program keeps
 * or shows (file names, text fields, the terminal) holds UTF-8. ASCII is
 * UTF-8 as it is; any other character takes 2 to 4 bytes:
 *
 *   U+0000..U+007F    0xxxxxxx
 *   U+0080..U+07FF    110xxxxx 10xxxxxx
 *   U+0800..U+FFFF    1110xxxx 10xxxxxx 10xxxxxx
 *   U+10000..U+10FFFF 11110xxx 10xxxxxx 10xxxxxx 10xxxxxx
 *
 * So a byte index is not a character index: move a text cursor with
 * utf8_next / utf8_prev, and delete a whole character (utf8_char_len).
 * Header only: any program can include it, native or POSIX.
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define UTF8_MAX 4                      /* bytes in one character, at most */
#define UTF8_REPLACEMENT 0xFFFD         /* what a broken sequence decodes to */

/* Write code point cp as UTF-8 into out (room for UTF8_MAX bytes; no NUL).
   Returns the number of bytes: 0 for a value that is no character. */
static inline int utf8_encode(uint32_t cp, char *out)
{
    if (cp < 0x80) {
        out[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp >= 0xD800 && cp <= 0xDFFF)   /* UTF-16's surrogates: not characters */
        return 0;
    if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    if (cp <= 0x10FFFF) {
        out[0] = (char)(0xF0 | (cp >> 18));
        out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[3] = (char)(0x80 | (cp & 0x3F));
        return 4;
    }
    return 0;
}

/* How many bytes the character starting with byte b takes (1 for a stray
   continuation byte or a bad lead byte: it is skipped on its own). */
static inline int utf8_char_len(unsigned char b)
{
    if (b < 0xC2) return 1;             /* ASCII, continuation, or overlong lead */
    if (b < 0xE0) return 2;
    if (b < 0xF0) return 3;
    if (b < 0xF5) return 4;
    return 1;
}

/* Decode the character at *s and move *s past it. A broken or cut-off
   sequence gives UTF8_REPLACEMENT and moves one byte, so a loop always ends.
   Stops at a NUL: returns 0 without moving. */
static inline uint32_t utf8_decode(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    if (p[0] == 0)
        return 0;
    int n = utf8_char_len(p[0]);
    if (n == 1) {
        *s += 1;
        return p[0] < 0x80 ? p[0] : UTF8_REPLACEMENT;
    }
    uint32_t cp = p[0] & (0x7F >> n);
    for (int i = 1; i < n; i++) {
        if ((p[i] & 0xC0) != 0x80) {    /* cut short (a NUL is not 10xxxxxx) */
            *s += 1;
            return UTF8_REPLACEMENT;
        }
        cp = (cp << 6) | (p[i] & 0x3F);
    }
    static const uint32_t least[5] = { 0, 0, 0x80, 0x800, 0x10000 };
    if (cp < least[n] || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
        *s += 1;                        /* overlong, too big, or a surrogate */
        return UTF8_REPLACEMENT;
    }
    *s += n;
    return cp;
}

/* The byte index of the character after the one at index i (i < len). */
static inline size_t utf8_next(const char *s, size_t len, size_t i)
{
    if (i >= len)
        return len;
    i++;
    while (i < len && ((unsigned char)s[i] & 0xC0) == 0x80)
        i++;
    return i;
}

/* The byte index of the character before index i (i > 0). */
static inline size_t utf8_prev(const char *s, size_t i)
{
    if (i == 0)
        return 0;
    i--;
    while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80)
        i--;
    return i;
}

/* How many characters the n bytes at s hold. */
static inline size_t utf8_count(const char *s, size_t n)
{
    size_t c = 0;
    for (size_t i = 0; i < n; i++)
        if (((unsigned char)s[i] & 0xC0) != 0x80)
            c++;
    return c;
}

/* ---- Editing a text buffer --------------------------------------------- *
 * A NUL-terminated buffer of `cap` bytes holding len bytes, with a cursor
 * at byte index cur (always at a character's start). A key event's ch goes
 * in with utf8_insert; Backspace and Delete take a whole character. */

/* Insert code point cp at the cursor and move the cursor past it. Returns 0,
   or -1 when it does not fit (the buffer is left as it was) or cp is no
   character. */
static inline int utf8_insert(char *buf, size_t cap, size_t *len, size_t *cur, uint32_t cp)
{
    char enc[UTF8_MAX];
    int n = utf8_encode(cp, enc);
    if (n == 0 || *len + (size_t)n + 1 > cap)
        return -1;
    for (size_t i = *len + 1; i-- > *cur;)          /* the NUL moves too */
        buf[i + (size_t)n] = buf[i];
    for (int i = 0; i < n; i++)
        buf[*cur + (size_t)i] = enc[i];
    *len += (size_t)n;
    *cur += (size_t)n;
    return 0;
}

/* Remove the character before the cursor (Backspace). */
static inline void utf8_backspace(char *buf, size_t *len, size_t *cur)
{
    if (*cur == 0)
        return;
    size_t from = utf8_prev(buf, *cur), n = *cur - from;
    for (size_t i = *cur; i <= *len; i++)           /* the NUL moves too */
        buf[i - n] = buf[i];
    *len -= n;
    *cur = from;
}

/* Remove the character after the cursor (Delete). */
static inline void utf8_delete(char *buf, size_t *len, size_t cur)
{
    if (cur >= *len)
        return;
    size_t n = utf8_next(buf, *len, cur) - cur;
    for (size_t i = cur + n; i <= *len; i++)
        buf[i - n] = buf[i];
    *len -= n;
}

/* Whether a key's character belongs in a text field: printable, not a
   control character (Enter, Tab, Backspace, Escape arrive as those). */
static inline int utf8_printable(uint32_t cp)
{
    return cp >= 0x20 && cp != 0x7F && !(cp >= 0x80 && cp < 0xA0);
}

/* The same for a field that is only typed at its end, as most short ones
   are (a name, a password), with an int length. */
static inline int utf8_append(char *buf, int cap, int *len, uint32_t cp)
{
    size_t l = (size_t)*len, c = l;
    if (cap <= 0 || utf8_insert(buf, (size_t)cap, &l, &c, cp) < 0)
        return -1;
    *len = (int)l;
    return 0;
}

static inline void utf8_pop(char *buf, int *len)
{
    size_t l = (size_t)*len, c = l;
    utf8_backspace(buf, &l, &c);
    *len = (int)l;
}

#ifdef __cplusplus
}
#endif
