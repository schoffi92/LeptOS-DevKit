/* SPDX-License-Identifier: LGPL-2.1-only
 * pack.c - see pack.h. */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include "pack.h"

#define MOST (64u << 20)                /* bytes, of a pack and of what is in it */

static uint32_t u16(const unsigned char *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t u32(const unsigned char *p) { return u16(p) | u16(p + 2) << 16; }

unsigned char *file_read(const char *path, size_t most, size_t *size, const char **why)
{
    unsigned char *b = 0;
    long n = -1;
    *why = 0;
    FILE *f = fopen(path, "rb");
    if (!f) { *why = strerror(errno); return 0; }
    if (fseek(f, 0, SEEK_END) == 0) n = ftell(f);
    if (n < 0 || fseek(f, 0, SEEK_SET) != 0) *why = "it cannot be read";
    else if ((size_t)n > most) *why = "it is too large";
    else if (!(b = malloc((size_t)n + 1))) *why = "not enough memory";
    else if (fread(b, 1, (size_t)n, f) != (size_t)n) *why = "it cannot be read";
    fclose(f);
    if (*why) { free(b); return 0; }
    b[n] = 0;
    *size = (size_t)n;
    return b;
}

const char *pack_from(struct pack *p, unsigned char *data, size_t size)
{
    *p = (struct pack){ data, size, 0, 0 };
    if (size >= 22 && size <= MOST)
        for (size_t at = size - 22, least = at > 65535 ? at - 65535 : 0;; at--) {
            const unsigned char *e = data + at;
            if (u32(e) == 0x06054b50 && at + 22 + u16(e + 20) == size) {
                uint32_t bytes = u32(e + 12), from = u32(e + 16);
                if (from > at || bytes > at - from) break;
                p->list = from;
                p->count = u16(e + 10);
                return 0;
            }
            if (at == least) break;
        }
    pack_close(p);
    return "it is not a pack, or damaged";
}

const char *pack_open(struct pack *p, const char *path)
{
    const char *why;
    size_t n;
    unsigned char *b = file_read(path, MOST, &n, &why);
    *p = (struct pack){ 0 };
    return b ? pack_from(p, b, n) : why;
}

void pack_close(struct pack *p) { free(p->data); *p = (struct pack){ 0 }; }

unsigned char *pack_get(const struct pack *p, const char *name, size_t *size)
{
    size_t at = p->list, want = strlen(name);
    for (unsigned i = 0; i < p->count; i++) {
        const unsigned char *e = p->data + at;
        if (at > p->size || p->size - at < 46 || u32(e) != 0x02014b50) return 0;
        uint32_t packed = u32(e + 20), full = u32(e + 24), n = u16(e + 28), local = u32(e + 42), how = u16(e + 10);
        size_t entry = 46 + (size_t)n + u16(e + 30) + u16(e + 32);
        if (p->size - at < entry) return 0;
        at += entry;
        if (n != want || memcmp(e + 46, name, n)) continue;
        if (u16(e + 8) & 1 || full > MOST || local > p->size || p->size - local < 30 || u32(p->data + local) != 0x04034b50) return 0;
        size_t from = (size_t)local + 30 + u16(p->data + local + 26) + u16(p->data + local + 28);
        if (from > p->size || p->size - from < packed) return 0;
        unsigned char *b = malloc((size_t)full + 1);
        if (!b) return 0;
        int good = 0;
        if (how == 0) { if ((good = packed == full)) memcpy(b, p->data + from, full); }
        else if (how == 8) {
            z_stream z = { .next_in = p->data + from, .avail_in = packed, .next_out = b, .avail_out = full + 1 };
            if (inflateInit2(&z, -15) == Z_OK) {
                good = inflate(&z, Z_FINISH) == Z_STREAM_END && z.total_out == full;
                inflateEnd(&z);
            }
        }
        if (!good || crc32(0, b, full) != u32(e + 16)) { free(b); return 0; }
        b[full] = 0;
        *size = full;
        return b;
    }
    return 0;
}
