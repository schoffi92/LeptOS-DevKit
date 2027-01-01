/*
 * pdfout.h - libpdfout.so: writing PDF files (docs/lept2d.md).
 *
 * Each page is a liblept2d canvas; what is drawn on it goes into the file
 * as lines, areas and text, not as a picture: sharp at any size, and the
 * text can be found and copied. Fonts go along, only with the letters used.
 *
 *   PdfOut *pdf = pdf_create("page.pdf");
 *   L2dCanvas *c = pdf_page(pdf, PDF_A4_WIDTH, PDF_A4_HEIGHT);
 *   l2d_text(c, font, 12, 72, 72, "Hello", 0xFF000000);
 *   if (pdf_finish(pdf) != 0) ...      the file could not be written
 *
 * Units are points, 1/72 inch; x, y from the page's top left corner, as on
 * a canvas in memory.
 */
#ifndef PDFOUT_H
#define PDFOUT_H

#include <time.h>

#include "lept2d.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PDF_A4_WIDTH      595.276
#define PDF_A4_HEIGHT     841.890
#define PDF_LETTER_WIDTH  612.0
#define PDF_LETTER_HEIGHT 792.0

typedef struct PdfOut PdfOut;

/* NULL: the file cannot be made. */
PdfOut *pdf_create(const char *path);

/* Begin a page. Its canvas is the file's (do not free it), good until the
   next page or pdf_finish. NULL: no memory. l2d_link on it leads to an
   address, with "#page=3" to a page of this file, with
   "#name" to a place in it (pdf_anchor). */
L2dCanvas *pdf_page(PdfOut *pdf, double width, double height);
int     pdf_page_count(const PdfOut *pdf);

/* What the file says about itself; NULL and 0: nothing. */
typedef struct {
    const char *title, *author, *subject, *keywords;    /* UTF-8 */
    const char *creator;                /* the program */
    const char *lang;                   /* "hu", "en-US" */
    time_t created;
} PdfInfo;
void    pdf_info(PdfOut *pdf, const PdfInfo *info);

/* An entry of the table of contents beside the pages, leading to page
   (from 1) at y. level: 0, or one more than the entry's above it. */
void    pdf_outline(PdfOut *pdf, int level, const char *title, int page, double y);

/* A place links lead to by name: l2d_link's "#name" (it may be called before
   or after). */
void    pdf_anchor(PdfOut *pdf, const char *name, int page, double y);

/* Write the rest, close the file and free pdf. 0, or -1: something could
   not be written (the file is then removed). */
int     pdf_finish(PdfOut *pdf);
/* Give up: free pdf and remove the file. */
void    pdf_cancel(PdfOut *pdf);

#ifdef __cplusplus
}
#endif
#endif
