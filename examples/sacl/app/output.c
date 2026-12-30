/* SPDX-License-Identifier: GPL-2.0-only
 * output.c - see output.h. */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "json.h"
#include "output.h"
#include "pack.h"

static void number(const struct json *doc, const char *key, float *v)
{
    const struct json *j = json_get(doc, key);
    if (j && j->type == JSON_NUMBER) *v = (float)j->number;
}

void output_load(const char *path, struct sacl_output *o)
{
    const char *why;
    size_t size;
    unsigned char *text = file_read(path, 4096, &size, &why);
    struct json *doc = text ? json_read((char *)text, size, &why) : 0;
    const struct json *protect = json_get(doc, "protect");
    *o = (struct sacl_output)SACL_OUTPUT_FIRST;
    if (protect && protect->type == JSON_FALSE) o->protect = 0;
    number(doc, "volume", &o->volume);
    number(doc, "highest", &o->highest);
    number(doc, "average", &o->average);
    number(doc, "low_cut", &o->low_cut);
    sacl_output_mend(o);
    json_free(doc);
    free(text);
}

const char *output_save(const char *path, const struct sacl_output *o)
{
    char temporary[600];
    if (snprintf(temporary, sizeof temporary, "%s.new", path) >= (int)sizeof temporary) return "its path is too long";
    FILE *f = fopen(temporary, "w");
    if (!f) return "the settings cannot be written";
    int bad = fprintf(f, "{\n  \"format\": 1,\n  \"volume\": %g,\n  \"protect\": %s,\n  \"highest\": %g,\n  \"average\": %g,\n  \"low_cut\": %g\n}\n",
                      o->volume, o->protect ? "true" : "false", o->highest, o->average, o->low_cut) < 0;
    bad |= fclose(f) != 0;
    if (bad || rename(temporary, path)) { unlink(temporary); return "the settings cannot be written"; }
    return 0;
}
