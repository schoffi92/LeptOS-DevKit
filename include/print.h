/*
 * print.h - libprint.so: printing (docs/printing.md): printers on the
 * network found and asked (IPP Everywhere), pages drawn with liblept2d and
 * sent as PDF or as pixels, whichever the printer takes.
 *
 *   static int draw(void *data, PrintJob *j) {
 *       L2dCanvas *c = print_page(j, PDF_A4_WIDTH, PDF_A4_HEIGHT);
 *       ...
 *   }
 *   PrintDocument d = { .title = "Letter", .pages = 1, .draw = draw };
 *   print_document(window, &d);             the dialog, and all the rest
 *
 * A job is a file in ~/.local/share/print; printd, a service of the user's
 * session, sends it: the program may end at once.
 */
#ifndef PRINT_H
#define PRINT_H

#include <stdint.h>

#include "lept2d.h"
#include "pdfout.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Printers --------------------------------------------------------------- */

enum { PRINT_PDF = 1, PRINT_PWG = 2, PRINT_URF = 4, PRINT_JPEG = 8 };
enum { PRINT_NORMAL, PRINT_FLIPPED, PRINT_ROTATED, PRINT_MANUAL_TUMBLE };
#define PRINT_MEDIA 60

typedef struct {
    char name[128];                     /* as found, or as the user calls it */
    char uri[400];                      /* ipp://192.168.1.20:631/ipp/print */
    char service[128];                  /* what it is found by when its address changes; "" */
    char model[128], place[128];
    /* What print_ask learns: */
    int  asked;
    int  formats;                       /* PRINT_PDF... */
    int  color, duplex;                 /* it can */
    int  copies;                        /* so many at once */
    int  dpi, gray, rgb;                /* for pixels: which it takes */
    int  back;                          /* how the back of a sheet is to be drawn */
    char media[PRINT_MEDIA][64];        /* "iso_a4_210x297mm" */
    int  nmedia, media_default;         /* -1: it did not say */
    int  state;                         /* 3 idle, 4 busy, 5 stopped */
    char trouble[200];                  /* "media-empty, toner-low" as the printer says it; "" */
} PrintPrinter;

/* Those that answer on this network within ms milliseconds; how many, -1.
   free() the array. */
int  print_find(PrintPrinter **out, int ms);
/* What it can do. 0, or -1: why says. */
int  print_ask(PrintPrinter *p, char *why, size_t nwhy);
/* An address as typed: "192.168.1.20", "ipp://host/ipp/print". 0, -1. */
int  print_address(const char *typed, char uri[400]);

/* The user's own: ~/.config/printers. The first is the usual one. */
int  print_printers(PrintPrinter **out);
int  print_printers_save(const PrintPrinter *p, int n);         /* 0, -1 */

/* A paper's size in points, and its name for people ("A4"). 0, -1. */
int  print_media_size(const char *media, double *width, double *height);
void print_media_name(const char *media, char *out, size_t n);

/* ---- Jobs --------------------------------------------------------------------- */

enum { PRINT_ONE_SIDE, PRINT_LONG_EDGE, PRINT_SHORT_EDGE };
typedef struct {
    int  copies;                        /* 0: 1 */
    int  from, to;                      /* pages, from 1; 0: all */
    int  sides;
    int  gray;                          /* without colour */
    char media[64];                     /* "": the printer's usual one, or the page's size */
} PrintOptions;

typedef struct PrintJob PrintJob;
/* p was asked already. path not NULL: no printer, a PDF file. NULL: errno. */
PrintJob  *print_begin(const PrintPrinter *p, const PrintOptions *o, const char *title, const char *path);
/* The next page, in points; it is fitted to the paper. Good until the next
   one. A page that is not wanted gives a canvas on which nothing happens.
   NULL: no memory, or the disk is full. */
L2dCanvas *print_page(PrintJob *j, double width, double height);
/* The paper chosen, or the printer's usual one: for a document that has no
   page size of its own. */
void       print_paper(PrintJob *j, double *width, double *height);
/* A PDF's outline and links are for its writer alone; NULL: pixels. */
PdfOut    *print_pdf(PrintJob *j);
int        print_pages(const PrintJob *j);      /* how many so far */
int        print_end(PrintJob *j);              /* hand it over: 0, or -1 (errno) */
void       print_cancel(PrintJob *j);
/* A file as it is (a PDF, a JPEG): -2: the printer does not take it. */
int        print_send_file(const PrintPrinter *p, const PrintOptions *o, const char *title, const char *path, int format);

/* ---- The queue ------------------------------------------------------------------ */

enum { PRINT_WAITING, PRINT_SENDING, PRINT_PRINTING, PRINT_DONE, PRINT_FAILED, PRINT_CANCELLED };
typedef struct {
    char id[32], title[200], printer[128];
    int  state, pages;                  /* pages 0: not known */
    int64_t time;                       /* when it was made */
    char what[200];                     /* what the printer, or the net, says */
} PrintStatus;
int  print_queue(PrintStatus **out);    /* the newest first; free() */
int  print_queue_cancel(const char *id);        /* a finished one: out of the list */

/* ---- In a program ------------------------------------------------------------------- */

typedef struct {
    const char *title;
    const char *program;                /* a PDF's maker; NULL */
    int  pages;                         /* 0: not known yet */
    int  current;                       /* the page looked at, from 1; 0: none */
    int  (*draw)(void *data, PrintJob *j);      /* every page, in order: 0, -1 */
    void *data;
} PrintDocument;
/* The dialog, then the printing. window: an MgfWidget. 1: printed, 0: the user
   thought better of it, -1: it failed (the user was told). */
struct MgfWidget;
int  print_document(struct MgfWidget *window, const PrintDocument *d);

#ifdef __cplusplus
}
#endif
#endif
