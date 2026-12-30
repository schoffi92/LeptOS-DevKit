/* SPDX-License-Identifier: GPL-2.0-only
 *
 * packpedal.c - packs a pedal as pack_pedal.py does, where there is no
 * Python (on LeptOS), but does not compare it with its effect:
 *
 *   packpedal PEDAL_FOLDER LICENCE_FILE SYSTEM=LIBRARY...
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include "json.h"
#include "pack.h"
#include "shelf.h"

#define MOST 24                 /* files in a pack */

struct zip { unsigned char *data; size_t size, room; struct { char name[80]; uint32_t crc, packed, size, at; } file[MOST]; int files; };

static void stop(const char *what, const char *why) { fprintf(stderr, "packpedal: %s%s%s\n", what, why ? ": " : "", why ? why : ""); exit(1); }

static void bytes(struct zip *z, const void *from, size_t n)
{
    if (z->size + n > z->room && !(z->data = realloc(z->data, z->room = (z->size + n) * 2))) stop("not enough memory", 0);
    memcpy(z->data + z->size, from, n);
    z->size += n;
}

static void number(struct zip *z, uint32_t v, int n) { unsigned char b[4]; for (int i = 0; i < n; i++) b[i] = (unsigned char)(v >> 8 * i); bytes(z, b, (size_t)n); }

/* What a file's head and its line in the list at the end have in common. */
static void head(struct zip *z, int i)
{
    number(z, 20, 2); number(z, 0x800, 2); number(z, 8, 2);
    number(z, 0, 2); number(z, (2026 - 1980) << 9 | 1 << 5 | 1, 2);     /* always the same date */
    number(z, z->file[i].crc, 4); number(z, z->file[i].packed, 4); number(z, z->file[i].size, 4);
    number(z, (uint32_t)strlen(z->file[i].name), 2); number(z, 0, 2);
}

static void add(struct zip *z, const char *name, const unsigned char *data, size_t size)
{
    z_stream s;
    const int i = z->files;
    if (i == MOST || strlen(name) >= sizeof z->file[0].name) stop("too many files, or a name too long", name);
    memset(&s, 0, sizeof s);
    if (deflateInit2(&s, 9, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) != Z_OK) stop("zlib does not start", 0);
    const size_t room = deflateBound(&s, (uLong)size);
    unsigned char *packed = malloc(room);
    if (!packed) stop("not enough memory", 0);
    s.next_in = (unsigned char *)data;
    s.avail_in = (uInt)size;
    s.next_out = packed;
    s.avail_out = (uInt)room;
    if (deflate(&s, Z_FINISH) != Z_STREAM_END) stop("zlib does not pack it", name);
    z->files++;
    strcpy(z->file[i].name, name);
    z->file[i].crc = (uint32_t)crc32(0, data, (uInt)size);
    z->file[i].packed = (uint32_t)s.total_out;
    z->file[i].size = (uint32_t)size;
    z->file[i].at = (uint32_t)z->size;
    number(z, 0x04034b50, 4);
    head(z, i);
    bytes(z, name, strlen(name));
    bytes(z, packed, s.total_out);
    deflateEnd(&s);
    free(packed);
}

static void end(struct zip *z)
{
    const uint32_t at = (uint32_t)z->size;
    for (int i = 0; i < z->files; i++) {
        number(z, 0x02014b50, 4); number(z, 3 << 8 | 20, 2);
        head(z, i);
        number(z, 0, 2); number(z, 0, 2); number(z, 0, 2); number(z, 0100644u << 16, 4); number(z, z->file[i].at, 4);
        bytes(z, z->file[i].name, strlen(z->file[i].name));
    }
    const uint32_t size = (uint32_t)z->size - at;
    number(z, 0x06054b50, 4); number(z, 0, 4); number(z, (uint32_t)z->files, 2); number(z, (uint32_t)z->files, 2);
    number(z, size, 4); number(z, at, 4); number(z, 0, 2);
}

static unsigned char *get(const char *folder, const char *name, size_t *size)
{
    char path[600];
    const char *why = "";
    snprintf(path, sizeof path, "%s%s%s", folder ? folder : "", folder ? "/" : "", name);
    unsigned char *b = file_read(path, 64 << 20, size, &why);
    if (!b) stop(path, why);
    return b;
}

static struct json *document(const char *folder, const char *name, unsigned char **text, size_t *size)
{
    const char *why = 0;
    *text = get(folder, name, size);
    struct json *doc = json_read((char *)*text, *size, &why);
    if (!doc) stop(name, why);
    if (!sacl_id_good(json_words(doc, "id"))) stop(name, "its id is not valid");
    return doc;
}

static void put(const struct zip *z, const char *folder, const char *id, const char *ending)
{
    char path[600];
    snprintf(path, sizeof path, "%s/%s.%s", folder, id, ending);
    FILE *f = fopen(path, "wb");
    int bad = !f || fwrite(z->data, 1, z->size, f) != z->size;
    if (f) bad |= fclose(f) != 0;
    if (bad) stop(path, "cannot be written");
    printf("%s.%s: %lu bytes\n", id, ending, (unsigned long)z->size);
}

int main(int argc, char **argv)
{
    static struct zip fx, pedal;
    unsigned char *effect_text, *pedal_text, *b;
    size_t effect_size, pedal_size, n, licence_size;
    char name[80];
    if (argc < 4) stop("packpedal PEDAL_FOLDER LICENCE_FILE SYSTEM=LIBRARY...", 0);
    const char *folder = argv[1];
    struct json *effect = document(folder, "effect.json", &effect_text, &effect_size), *doc = document(folder, "pedal.json", &pedal_text, &pedal_size);
    unsigned char *licence = get(0, argv[2], &licence_size);
    const char *source = json_words(effect, "source"), *face = json_words(doc, "face");
    if (!source || !face) stop(folder, "no source, or no face");
    add(&fx, "effect.json", effect_text, effect_size);
    for (int i = 3; i < argc; i++) {
        const char *is = strchr(argv[i], '=');
        if (!is || is - argv[i] > 40) stop("not SYSTEM=LIBRARY", argv[i]);
        snprintf(name, sizeof name, "lib/%.*s.so", (int)(is - argv[i]), argv[i]);
        add(&fx, name, b = get(0, is + 1, &n), n);
        free(b);
    }
    add(&fx, source, b = get(folder, strrchr(source, '/') ? strrchr(source, '/') + 1 : source, &n), n);
    free(b);
    add(&fx, "LICENSE", licence, licence_size);
    end(&fx);
    add(&pedal, "pedal.json", pedal_text, pedal_size);
    add(&pedal, face, b = get(folder, face, &n), n);
    free(b);
    snprintf(name, sizeof name, "effects/%s.saclfx", json_words(effect, "id"));
    add(&pedal, name, fx.data, fx.size);
    add(&pedal, "LICENSE", licence, licence_size);
    end(&pedal);
    put(&fx, folder, json_words(effect, "id"), "saclfx");
    put(&pedal, folder, json_words(doc, "id"), "saclpedal");
    json_free(effect);
    json_free(doc);
    free(effect_text); free(pedal_text); free(licence); free(fx.data); free(pedal.data);
    return 0;
}
