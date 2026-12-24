/*
 * xml.h - a small XML parser: enough of XML for Qt Designer .ui forms.
 *
 * It parses a buffer IN PLACE (names, attribute values and text are
 * 0-terminated inside it, entities decoded) into a tree of nodes taken from a
 * caller-supplied arena. No malloc and no C library, so native programs, POSIX
 * apps and host tools can all use it.
 *
 * Supported: elements, single- or double-quoted attributes, self-closing tags,
 * text, comments, the <?xml ...?> declaration, and the entities
 * &lt; &gt; &amp; &quot; &apos; &#N; &#xN; (numeric ones encoded as UTF-8).
 * Not supported (an error): DOCTYPE, CDATA, other processing instructions.
 *
 *   struct xml_err err;
 *   static unsigned char arena[64 * 1024];
 *   struct xml_node *root = xml_parse(buf, len, arena, sizeof arena, &err);
 *   if (!root) ... err.line, err.msg ...
 */
#ifndef XML_H
#define XML_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

struct xml_attr {
    const char *name;
    const char *value;
    struct xml_attr *next;
};

struct xml_node {
    const char *name;           /* element name */
    const char *text;           /* its text, if it has no child elements ("" if none) */
    struct xml_attr *attrs;
    struct xml_node *parent, *first, *last, *next;  /* tree links */
    int line;                   /* where its start tag is, from 1 */
};

struct xml_err {
    int line;
    char msg[160];
};

/* Parse buf[0..len) (modified in place; buf[len] need not be 0). Returns the
   root element, or NULL with *err filled in. */
struct xml_node *xml_parse(char *buf, size_t len, void *arena, size_t arena_size,
                           struct xml_err *err);

/* The value of attribute `name`, or NULL. */
const char *xml_attr(const struct xml_node *n, const char *name);

/* The first child element named `name` (NULL = any), or NULL. */
struct xml_node *xml_child(const struct xml_node *n, const char *name);

/* The next sibling after `n` named `name` (NULL = any), or NULL. */
struct xml_node *xml_next(const struct xml_node *n, const char *name);

/* 1 if the two strings are equal (a helper that needs no C library). */
int xml_eq(const char *a, const char *b);


#ifdef __cplusplus
}
#endif
#endif
