/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * json.h - reads and writes the small JSON files of SACL.
 */
#ifndef SACL_JSON_H
#define SACL_JSON_H

#include <stddef.h>

enum json_type { JSON_NULL, JSON_FALSE, JSON_TRUE, JSON_NUMBER, JSON_TEXT, JSON_LIST, JSON_OBJECT };

struct json {
    enum json_type type;
    char *key;                          /* in an object */
    char *text;                         /* JSON_TEXT: UTF-8, no zero in it */
    double number;
    struct json *child, *next;          /* a list's or object's first; the one after */
};

/* 0 and *why if it is not JSON. json_free() it. */
struct json *json_read(const char *text, size_t size, const char **why);
void json_free(struct json *);

/* What an object has under a key, or 0 (also if it is no object, or 0). */
struct json *json_get(const struct json *, const char *key);
const char *json_words(const struct json *, const char *key);   /* a text's, or 0 */

/* To make one. All give 0 if there is no memory; json_add then frees
   `child`, so only the end result needs looking at: *bad is set. */
struct json *json_new(enum json_type);
struct json *json_new_text(const char *);
struct json *json_new_number(double);
struct json *json_copy(const struct json *);
struct json *json_add(struct json *to, const char *key, struct json *child, int *bad);

/* free() it. 0: no memory. */
char *json_print(const struct json *);

#endif
