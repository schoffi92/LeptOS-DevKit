/*
 * officefile.h - liboffice.so: the files inside office documents
 * (docs/office.md).
 *
 * DOCX, XLSX, ODT and ODS are zip archives of XML files and pictures. Here
 * is reading and writing the archive, and an XML file as a tree in memory.
 */
#ifndef OFFICEFILE_H
#define OFFICEFILE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- The archive -------------------------------------------------------------- */

typedef struct OfZip OfZip;

OfZip  *of_zip_open(const char *path);                  /* NULL: not a zip file, or damaged */
OfZip  *of_zip_memory(const void *data, size_t size);   /* a copy is kept */
void    of_zip_close(OfZip *z);
int     of_zip_count(const OfZip *z);
const char *of_zip_name(const OfZip *z, int i);
/* A file, unpacked, with a 0 byte after it; free() it. NULL: it is not
   there, or damaged (its checksum is compared). */
uint8_t *of_zip_read(OfZip *z, const char *name, size_t *size);

typedef struct OfZipOut OfZipOut;

OfZipOut *of_zip_create(const char *path);
/* Add a file; compress 0: as it is (an ODF's "mimetype"). -1: failed. */
int     of_zip_add(OfZipOut *z, const char *name, const void *data, size_t size, int compress);
/* The end of the archive. 0, or -1: something failed; then the file is
   removed. */
int     of_zip_finish(OfZipOut *z);

/* ---- XML ------------------------------------------------------------------------- */

/* A tree of elements and texts. Names have the short prefixes of the
   formats' own documents ("w:p", "text:span"), whatever prefixes the file
   uses; names in no known namespace have none. */
typedef struct OfNode OfNode;
struct OfNode {
    const char *name;                   /* NULL: a text */
    const char *text;                   /* a text's */
    const char **attrs;                 /* name, value, ..., NULL */
    OfNode *parent, *child, *last, *next;
};

/* The document: a node named "" whose child is the outermost element.
   NULL: not well-formed XML; error (if not NULL): why, and in which line. */
OfNode *of_xml_parse(const void *data, size_t size, char *error, size_t error_size);
OfNode *of_xml_read(OfZip *z, const char *name);        /* of_zip_read and of_xml_parse */
void    of_xml_free(OfNode *root);                      /* the one of_xml_parse gave */

OfNode *of_child(const OfNode *n, const char *name);    /* the first so named; NULL: none (or n is NULL) */
OfNode *of_next(const OfNode *n, const char *name);     /* the next brother so named */
OfNode *of_find(const OfNode *n, const char *path);     /* of_child, step by step: "w:rPr/w:b" */
const char *of_attr(const OfNode *n, const char *name); /* NULL: it has none */
int     of_is(const OfNode *n, const char *name);
/* All text under n, one after the other; free() it. */
char   *of_text(const OfNode *n);

/* Text being written, XML mostly. free() p at the end; failed: memory ran
   out. */
typedef struct { char *p; size_t n, cap; int failed; } OfOut;
void    of_put(OfOut *o, const char *s);                /* as it is */
void    of_putf(OfOut *o, const char *how, ...) __attribute__((format(printf, 2, 3)));
void    of_put_text(OfOut *o, const char *s);           /* escaped; characters XML forbids are left out */

#ifdef __cplusplus
}
#endif
#endif
