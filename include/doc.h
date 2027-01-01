/*
 * doc.h - liboffice.so: text documents, DOCX and ODT, to look at
 * (docs/office.md).
 *
 *   char why[200];
 *   OfDoc *d = doc_open("letter.docx", why, sizeof why);
 *   doc_layout(d, tl_fonts_system());
 *   for (int i = 0; i < doc_pages(d); i++)
 *       doc_draw(d, i, canvas);        ... each on its own page
 *
 * Units are points; x, y from a page's top left corner. Places in the text
 * are byte offsets in doc_text: all the document's text in reading order,
 * a '\n' after each paragraph.
 */
#ifndef DOC_H
#define DOC_H

#include "textlayout.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OfDoc OfDoc;

/* NULL: not a document it can read; why says so, in English. */
OfDoc  *doc_open(const char *path, char *why, size_t why_size);
void    doc_close(OfDoc *d);
/* HTML, as mails have it, on one endless page `width` points wide. Its
   pictures come from fetch(data, address): the file, allocated, or NULL;
   also later, when it is drawn. The library itself fetches nothing.
   Styles in <style> are not read. NULL: memory ran out. */
typedef void *(*DocFetch)(void *data, const char *address, size_t *n);
OfDoc  *doc_from_html(const char *html, size_t n, double width, DocFetch fetch, void *data);
int     doc_remote(const OfDoc *d);     /* how many pictures on the net it has that did not come */
/* "title", "author", "subject", "lang", "format"; "" if it does not say. */
const char *doc_info(const OfDoc *d, const char *what);

/* Set it into pages; before anything below. The fonts stay the caller's,
   and stay until doc_close. 0, or -1: memory ran out. */
int     doc_layout(OfDoc *d, TlFonts *fonts);
int     doc_pages(const OfDoc *d);
void    doc_page_size(const OfDoc *d, int page, double *width, double *height);
double  doc_page_used(const OfDoc *d, int page);        /* how far down there is something */
void    doc_draw(OfDoc *d, int page, L2dCanvas *c);
/* Only what is between top and bottom, in points down the page. */
void    doc_draw_part(OfDoc *d, int page, L2dCanvas *c, double top, double bottom);

const char *doc_text(const OfDoc *d, size_t *length);
/* The next place of `what` at or after from (backward: before from); its
   length in *length. Capitals and small letters are the same. -1: none. */
long    doc_find(const OfDoc *d, const char *what, size_t from, int backward, size_t *length);
/* The place in the text nearest to a point of a page; -1: no text there. */
long    doc_hit(const OfDoc *d, int page, double x, double y);
/* The boxes covering from..to on a page. */
void    doc_boxes(const OfDoc *d, int page, size_t from, size_t to,
                  void (*box)(void *data, double x, double y, double w, double h), void *data);
/* The page a place is on, and how far down. */
int     doc_page_of(const OfDoc *d, size_t offset, double *y);

/* The link at a point: an address, or "#name", a place in the document,
   which doc_anchor finds (its page, or -1). NULL: none. */
const char *doc_link_at(const OfDoc *d, int page, double x, double y);
int     doc_anchor(const OfDoc *d, const char *name, double *y);

/* The headings: the i-th's level (from 0), text and place; 0, or -1. */
typedef struct { int level, page; double y; const char *title; } DocHeading;
int     doc_heading(const OfDoc *d, int i, DocHeading *h);

/* All pages as a PDF, with links and headings. 0, or -1. */
int     doc_export_pdf(OfDoc *d, const char *path);

#ifdef __cplusplus
}
#endif
#endif
