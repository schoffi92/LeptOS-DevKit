/* SPDX-License-Identifier: LGPL-2.1-only
 * json.c - see json.h. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "json.h"

#define DEEP 32
#define MANY 4096

struct in { const char *p, *end, *why; };

static struct json *no(struct in *in, const char *why) { if (!in->why) in->why = why; return 0; }
static void space(struct in *in) { while (in->p < in->end && (*in->p == ' ' || *in->p == '\t' || *in->p == '\n' || *in->p == '\r')) in->p++; }

struct json *json_new(enum json_type type)
{
    struct json *j = calloc(1, sizeof *j);
    if (j) j->type = type;
    return j;
}

struct json *json_new_text(const char *s)
{
    struct json *j = json_new(JSON_TEXT);
    if (j && !(j->text = strdup(s))) { free(j); j = 0; }
    return j;
}

struct json *json_new_number(double v)
{
    struct json *j = json_new(JSON_NUMBER);
    if (j) j->number = v;
    return j;
}

void json_free(struct json *j)
{
    while (j) {
        struct json *next = j->next;
        json_free(j->child);
        free(j->key);
        free(j->text);
        free(j);
        j = next;
    }
}

static int hex4(const char *p, unsigned *out)
{
    *out = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i];
        int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (v < 0) return 0;
        *out = *out * 16 + (unsigned)v;
    }
    return 1;
}

static char *words(struct in *in)               /* at the first quote */
{
    const char *p = ++in->p;
    while (p < in->end && *p != '"') p += *p == '\\' ? 2 : 1;
    if (p >= in->end) { no(in, "a text without an end"); return 0; }
    char *s = malloc((size_t)(p - in->p) + 1), *o = s;      /* it only gets shorter */
    if (!s) { no(in, "not enough memory"); return 0; }
    const char *end = p;
    for (p = in->p; p < end;) {
        unsigned char c = (unsigned char)*p++;
        if (c < 32) goto bad;
        if (c != '\\') { *o++ = (char)c; continue; }
        switch (c = (unsigned char)*p++) {
        case 'n': *o++ = '\n'; break;
        case 't': *o++ = '\t'; break;
        case 'r': *o++ = '\r'; break;
        case 'b': *o++ = '\b'; break;
        case 'f': *o++ = '\f'; break;
        case '"': case '\\': case '/': *o++ = (char)c; break;
        case 'u': {
            unsigned u, low;
            if (end - p < 4 || !hex4(p, &u)) goto bad;
            p += 4;
            if (u >= 0xd800 && u < 0xdc00) {
                if (end - p < 6 || p[0] != '\\' || p[1] != 'u' || !hex4(p + 2, &low) || low < 0xdc00 || low > 0xdfff) goto bad;
                p += 6;
                u = 0x10000 + ((u - 0xd800) << 10) + (low - 0xdc00);
            } else if ((u >= 0xdc00 && u < 0xe000) || !u) goto bad;
            if (u < 0x80) *o++ = (char)u;
            else if (u < 0x800) { *o++ = (char)(0xc0 | u >> 6); *o++ = (char)(0x80 | (u & 63)); }
            else if (u < 0x10000) { *o++ = (char)(0xe0 | u >> 12); *o++ = (char)(0x80 | (u >> 6 & 63)); *o++ = (char)(0x80 | (u & 63)); }
            else { *o++ = (char)(0xf0 | u >> 18); *o++ = (char)(0x80 | (u >> 12 & 63)); *o++ = (char)(0x80 | (u >> 6 & 63)); *o++ = (char)(0x80 | (u & 63)); }
            break;
        }
        default: goto bad;
        }
    }
    *o = 0;
    in->p = end + 1;
    return s;
bad:
    free(s);
    no(in, "a text with something in it that may not be there");
    return 0;
}

static struct json *value(struct in *in, int deep)
{
    static const struct { const char *word; enum json_type type; } fixed[] = { { "null", JSON_NULL }, { "false", JSON_FALSE }, { "true", JSON_TRUE } };
    space(in);
    if (in->p >= in->end) return no(in, "it ends too early");
    if (deep > DEEP) return no(in, "too deep");
    struct json *j;
    char c = *in->p;
    if (c == '"') {
        char *s = words(in);
        if (!s) return 0;
        if (!(j = json_new(JSON_TEXT))) { free(s); return no(in, "not enough memory"); }
        j->text = s;
        return j;
    }
    if (c == '{' || c == '[') {
        const char close = c == '{' ? '}' : ']';
        if (!(j = json_new(c == '{' ? JSON_OBJECT : JSON_LIST))) return no(in, "not enough memory");
        struct json **at = &j->child;
        int many = 0;
        in->p++;
        space(in);
        if (in->p < in->end && *in->p == close) { in->p++; return j; }
        for (;;) {
            char *key = 0;
            if (++many > MANY) { no(in, "too many things in one place"); break; }
            if (c == '{') {
                space(in);
                if (in->p >= in->end || *in->p != '"') { no(in, "a name is missing"); break; }
                if (!(key = words(in))) break;
                space(in);
                if (json_get(j, key)) { free(key); no(in, "the same name twice"); break; }
                if (in->p >= in->end || *in->p != ':') { free(key); no(in, "a colon is missing"); break; }
                in->p++;
            }
            if (!(*at = value(in, deep + 1))) { free(key); break; }
            (*at)->key = key;
            at = &(*at)->next;
            space(in);
            if (in->p < in->end && *in->p == ',') { in->p++; continue; }
            if (in->p < in->end && *in->p == close) { in->p++; return j; }
            no(in, "a comma or a bracket is missing");
            break;
        }
        json_free(j);
        return 0;
    }
    for (int i = 0; i < 3; i++) {
        size_t n = strlen(fixed[i].word);
        if ((size_t)(in->end - in->p) >= n && !memcmp(in->p, fixed[i].word, n)) {
            in->p += n;
            j = json_new(fixed[i].type);
            return j ? j : no(in, "not enough memory");
        }
    }
    char n[48], *end;
    size_t k = 0;
    while (in->p + k < in->end && k < sizeof n - 1 && in->p[k] && strchr("0123456789+-.eE", in->p[k])) { n[k] = in->p[k]; k++; }
    n[k] = 0;
    double v = strtod(n, &end);
    if (!k || end != n + k || n[0] == '+' || n[0] == '.' || !isfinite(v)) return no(in, "something that is no value");
    in->p += k;
    j = json_new_number(v);
    return j ? j : no(in, "not enough memory");
}

struct json *json_read(const char *text, size_t size, const char **why)
{
    struct in in = { text, text + size, 0 };
    if (size >= 3 && !memcmp(text, "\357\273\277", 3)) in.p += 3;
    struct json *j = value(&in, 0);
    space(&in);
    if (j && in.p != in.end) { json_free(j); j = no(&in, "something comes after its end"); }
    if (why) *why = in.why;
    return j;
}

struct json *json_get(const struct json *j, const char *key)
{
    if (!j || j->type != JSON_OBJECT) return 0;
    for (struct json *c = j->child; c; c = c->next) if (c->key && !strcmp(c->key, key)) return c;
    return 0;
}

const char *json_words(const struct json *j, const char *key)
{
    const struct json *c = json_get(j, key);
    return c && c->type == JSON_TEXT ? c->text : 0;
}

struct json *json_add(struct json *to, const char *key, struct json *child, int *bad)
{
    char *k = 0;
    if (!to || !child || (key && !(k = strdup(key)))) { json_free(child); *bad = 1; return 0; }
    child->key = k;
    struct json **at = &to->child;
    while (*at) at = &(*at)->next;
    return *at = child;
}

struct json *json_copy(const struct json *j)
{
    struct json *o = json_new(j->type);
    int bad = !o;
    if (o) {
        o->number = j->number;
        if (j->text && !(o->text = strdup(j->text))) bad = 1;
        for (const struct json *c = j->child; c && !bad; c = c->next) json_add(o, c->key, json_copy(c), &bad);
    }
    if (bad) { json_free(o); return 0; }
    return o;
}

/* ---- Writing ------------------------------------------------------------ */

struct out { char *s; size_t n, room; int bad; };

static void put(struct out *o, const char *s, size_t n)
{
    if (o->bad) return;
    if (o->n + n + 1 > o->room) {
        size_t room = (o->n + n + 1) * 2;
        char *t = realloc(o->s, room);
        if (!t) { o->bad = 1; return; }
        o->s = t;
        o->room = room;
    }
    memcpy(o->s + o->n, s, n);
    o->s[o->n += n] = 0;
}

static void put_words(struct out *o, const char *s)
{
    char b[8];
    put(o, "\"", 1);
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') { b[0] = '\\'; b[1] = *s; put(o, b, 2); }
        else if ((unsigned char)*s < 32) put(o, b, (size_t)snprintf(b, sizeof b, "\\u%04x", (unsigned)*s));
        else put(o, s, 1);
    }
    put(o, "\"", 1);
}

static int plain(const struct json *j)          /* fits on a line */
{
    int n = 0;
    for (const struct json *c = j->child; c; c = c->next, n++) if (c->child) return 0;
    return n <= 4;
}

static void print(struct out *o, const struct json *j, int deep)
{
    char b[40];
    int n = 0;
    switch (j->type) {
    case JSON_NULL: put(o, "null", 4); return;
    case JSON_FALSE: put(o, "false", 5); return;
    case JSON_TRUE: put(o, "true", 4); return;
    case JSON_TEXT: put_words(o, j->text ? j->text : ""); return;
    case JSON_NUMBER:
        if (j->number == floor(j->number) && fabs(j->number) < 1e15) {
            put(o, b, (size_t)snprintf(b, sizeof b, "%.0f", j->number));
            return;
        }
        for (int digits = 1; digits <= 17; digits++) {
            n = snprintf(b, sizeof b, "%.*g", digits, j->number);
            if (strtod(b, 0) == j->number) break;
        }
        put(o, b, (size_t)n);
        return;
    default: break;
    }
    const int line = plain(j), object = j->type == JSON_OBJECT;
    put(o, object ? "{" : "[", 1);
    for (const struct json *c = j->child; c; c = c->next) {
        if (!line) { put(o, "\n", 1); for (int i = 0; i <= deep; i++) put(o, "  ", 2); }
        if (object) { put_words(o, c->key ? c->key : ""); put(o, ": ", 2); }
        print(o, c, deep + 1);
        if (c->next) put(o, ", ", line ? 2 : 1);
    }
    if (!line) { put(o, "\n", 1); for (int i = 0; i < deep; i++) put(o, "  ", 2); }
    put(o, object ? "}" : "]", 1);
}

char *json_print(const struct json *j)
{
    struct out o = { 0 };
    print(&o, j, 0);
    put(&o, "\n", 1);
    if (o.bad) { free(o.s); return 0; }
    return o.s;
}
