/*
 * sheet.h - libsheet.so: spreadsheets without a window (docs/sheet.md).
 *
 *   ShBook *b = sh_new();
 *   ShSheet *s = sh_sheet(b, 0);
 *   sh_enter(s, 0, 0, "12");                as if typed into A1
 *   sh_enter(s, 1, 0, "=A1*2");             A2
 *   char t[SH_SHOWN];
 *   sh_shown(s, 1, 0, t, sizeof t, NULL);   "24"
 *   sh_free(b);
 *
 * Rows and columns count from 0. Every change recalculates what depends on
 * it (sh_hold puts that off) and can be undone. A book is one thread's at a
 * time.
 */
#ifndef SHEET_H
#define SHEET_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SH_ROWS  1048576
#define SH_COLS  16384
#define SH_SHOWN 1024                   /* enough for any number shown */

typedef struct ShBook ShBook;
typedef struct ShSheet ShSheet;

typedef struct { int r0, c0, r1, c1; } ShRange;         /* both ends are in it */

/* ---- The book and its sheets -------------------------------------------------- */

ShBook  *sh_new(void);                                  /* one empty sheet, "Sheet1"; NULL: no memory */
void     sh_free(ShBook *b);
/* How numbers and dates are typed and shown: "en", "hu", "de", "fr" ("hu_HU"
   too); others as "en". Formulas are typed with ';' between arguments where
   the comma is the decimal sign. */
void     sh_set_locale(ShBook *b, const char *lang);
char     sh_separator(const ShBook *b);                 /* ',' or ';' */

int      sh_sheets(const ShBook *b);
ShSheet *sh_sheet(const ShBook *b, int i);              /* NULL: no such */
ShSheet *sh_sheet_named(const ShBook *b, const char *name);
int      sh_sheet_index(const ShSheet *s);
const char *sh_sheet_name(const ShSheet *s);
ShBook  *sh_book(const ShSheet *s);
ShSheet *sh_sheet_add(ShBook *b, int at, const char *name);  /* name NULL: "SheetN"; NULL: a bad or used name */
int      sh_sheet_remove(ShSheet *s);                   /* -1: the last one */
int      sh_sheet_rename(ShSheet *s, const char *name); /* -1: a bad or used name */
void     sh_sheet_move(ShSheet *s, int to);

/* Names for places and values: "rate" for "Sheet1!$B$2" (sheet NULL: in the
   whole book). text NULL or "" removes it. -1: not a name, or not a formula. */
int      sh_name_set(ShBook *b, ShSheet *sheet, const char *name, const char *text);
int      sh_name_get(const ShBook *b, int i, const char **name, ShSheet **sheet, char *text, size_t n);
                                                        /* the i-th; -1: no more */

/* ---- What is in a cell ---------------------------------------------------------- */

enum { SH_EMPTY, SH_NUMBER, SH_TEXT, SH_BOOL, SH_ERROR };
enum { SH_ERR_NULL = 1, SH_ERR_DIV0, SH_ERR_VALUE, SH_ERR_REF, SH_ERR_NAME, SH_ERR_NUM, SH_ERR_NA, SH_ERR_CIRC };

typedef struct {
    int type;                           /* SH_*: of a formula, its result's */
    double number;                      /* SH_NUMBER; SH_BOOL: 0 or 1 */
    int error;                          /* SH_ERR_* */
    const char *text;                   /* SH_TEXT: until the cell changes */
} ShValue;

ShValue  sh_value(const ShSheet *s, int row, int col);
const char *sh_error_name(int error);                   /* "#DIV/0!" */
int      sh_is_formula(const ShSheet *s, int row, int col);

/* Put in what was typed: a formula from '=' on, a number, a date, a time, a
   percentage (which also set the cell's format, if it has none), TRUE,
   FALSE, or else text; "'" before anything makes it text; "" empties the
   cell. -1: a formula that cannot be read: nothing changed, why says why. */
int      sh_enter(ShSheet *s, int row, int col, const char *typed);
int      sh_enter_why(ShSheet *s, int row, int col, const char *typed, char *why, size_t n);
/* What sh_enter would take to make the cell what it is. It returns the whole
   length, like snprintf. */
size_t   sh_input(const ShSheet *s, int row, int col, char *out, size_t n);
/* The value as the cell shows it. color (may be NULL): the format's own
   ("[Red]"), or -1. */
size_t   sh_shown(const ShSheet *s, int row, int col, char *out, size_t n, long *color);

void     sh_set_number(ShSheet *s, int row, int col, double v);
void     sh_set_text(ShSheet *s, int row, int col, const char *text);
void     sh_set_bool(ShSheet *s, int row, int col, int v);
void     sh_set_error(ShSheet *s, int row, int col, int error);

/* What of a range to clear: */
enum { SH_CONTENTS = 1, SH_FORMATS = 2, SH_ALL = 3 };
void     sh_clear(ShSheet *s, ShRange r, int what);

/* The rows and columns in use: 0..rows-1, 0..cols-1. */
void     sh_used(const ShSheet *s, int *rows, int *cols);
/* The next column after col (-1 to start) with something in it; -1: none. */
int      sh_next_col(const ShSheet *s, int row, int col);
/* The same for rows. */
int      sh_next_row(const ShSheet *s, int row);
/* How far rows and columns with a size or look of their own go. */
void     sh_extent(const ShSheet *s, int *rows, int *cols);
/* The next row after `row` that may not have the default height: one with a
   height set, or with wrapped or larger text. -1: none. */
int      sh_next_tall(const ShSheet *s, int row);

/* Between sh_hold(b, 1) and sh_hold(b, 0) nothing is recalculated: for many
   changes at once. */
void     sh_hold(ShBook *b, int on);
void     sh_recalc(ShBook *b);                          /* everything, now */

/* ---- How it looks -------------------------------------------------------------------- */

enum { SH_ALIGN_AUTO, SH_ALIGN_LEFT, SH_ALIGN_CENTER, SH_ALIGN_RIGHT, SH_ALIGN_JUSTIFY };
enum { SH_VALIGN_BOTTOM, SH_VALIGN_MIDDLE, SH_VALIGN_TOP };
enum { SH_LINE_NONE, SH_LINE_THIN, SH_LINE_MEDIUM, SH_LINE_THICK, SH_LINE_DASHED, SH_LINE_DOTTED, SH_LINE_DOUBLE };
enum { SH_LEFT, SH_RIGHT, SH_TOP, SH_BOTTOM };

typedef struct { uint8_t line; uint32_t color; } ShBorder;
typedef struct {
    char    font[64];                   /* "": the book's */
    float   size;                       /* points; 0: the book's */
    uint8_t bold, italic, underline, strike;
    long    color, fill;                /* 0xRRGGBB, or -1: automatic, none */
    uint8_t align, valign, wrap, indent;
    ShBorder border[4];                 /* SH_LEFT... */
    char    format[96];                 /* "": General */
    uint8_t unlocked;                   /* kept for files */
} ShStyle;

void     sh_style_init(ShStyle *st);                    /* a cell nobody has touched */
const ShStyle *sh_style(const ShSheet *s, int row, int col);    /* the cell's, its row's or column's */
/* Change styles over a range: change is called with each style found there
   (once per different one). Whole columns and rows keep theirs as such. */
void     sh_restyle(ShSheet *s, ShRange r, void (*change)(void *data, ShStyle *st), void *data);

/* Sizes in points; 0: the default. Hidden: -1. */
double   sh_col_width(const ShSheet *s, int col);
double   sh_row_height(const ShSheet *s, int row);
void     sh_set_col_width(ShSheet *s, int first, int last, double width);
void     sh_set_row_height(ShSheet *s, int first, int last, double height);

int      sh_merge(ShSheet *s, ShRange r);               /* -1: it cuts another one */
void     sh_unmerge(ShSheet *s, ShRange r);             /* all that touch r */
int      sh_merged(const ShSheet *s, int row, int col, ShRange *out);   /* 1: in one */
int      sh_merge_at(const ShSheet *s, int i, ShRange *out);            /* the i-th; -1: no more */

/* The rows above and columns left of a cell stay in view (0, 0: none). */
void     sh_freeze(ShSheet *s, int rows, int cols);
void     sh_frozen(const ShSheet *s, int *rows, int *cols);

/* The book's font: that of cells that name none. */
void     sh_book_font(const ShBook *b, const char **name, double *size);
void     sh_set_book_font(ShBook *b, const char *name, double size);
/* What columns and rows without a size of their own have, in points. */
void     sh_default_size(const ShSheet *s, double *width, double *height);

int      sh_hidden(const ShSheet *s);                   /* the sheet itself */
void     sh_set_hidden(ShSheet *s, int on);
int      sh_gridlines(const ShSheet *s);
void     sh_set_gridlines(ShSheet *s, int on);
/* A range with a filter: its first row is the header. NULL: none. */
int      sh_filter(const ShSheet *s, ShRange *out);     /* 1: there is one */
void     sh_set_filter(ShSheet *s, const ShRange *r);

/* ---- Paper ------------------------------------------------------------------------------- */

typedef struct {
    double  width, height;              /* points, upright (A4: 595.3, 841.9) */
    int     landscape;
    double  left, right, top, bottom;   /* margins */
    double  scale;                      /* 1: as big as it is */
    int     fit_width, fit_height;      /* on so many pages at most; 0: any */
    int     gridlines, headings, center;
    int     title0, title1;             /* rows again on every page; -1: none */
    char    header[128], footer[128];   /* "&L&F&C&A&RPage &P of &N", as Excel has them:
                                           &P page, &N pages, &D date, &T time, &F file, &A sheet */
} ShPage;
void     sh_page(const ShSheet *s, ShPage *out);
void     sh_set_page(ShSheet *s, const ShPage *p);

/* ---- Charts -------------------------------------------------------------------------------- */

enum { SH_COLUMNS_CHART, SH_BARS_CHART, SH_LINE_CHART, SH_AREA_CHART, SH_PIE_CHART, SH_SCATTER_CHART };
enum { SH_NOT_STACKED, SH_STACKED, SH_PERCENT };
#define SH_SERIES 24
typedef struct {
    int     type, stacked;
    int     row, col;                   /* its left top corner: in this cell, */
    double  dx, dy, width, height;      /* so far into it; points */
    char    title[128], xtitle[64], ytitle[64];
    int     legend;
    int     n;                          /* series */
    /* Ranges as in formulas: they follow their cells. name: a cell, or
       "\"text\"". labels: what stands along the axis (scatter: the xs). */
    struct { char name[128], values[128], labels[128]; long color; } series[SH_SERIES];
} ShChart;
int      sh_charts(const ShSheet *s);
int      sh_chart(const ShSheet *s, int i, ShChart *out);       /* -1: no such */
/* i == sh_charts(s): one more; c NULL: away with it. -1: a range that is
   none. */
int      sh_set_chart(ShSheet *s, int i, const ShChart *c);
long     sh_chart_color(int i);                         /* what a series with color -1 gets */
/* "Data!$A$1:$B$9" as own would read it. -1: not a range. */
int      sh_parse_area(ShSheet *own, const char *text, ShSheet **sheet, ShRange *out);

/* ---- Rows, columns, copies --------------------------------------------------------------- */

/* Formulas follow their cells; what a deleted cell was to them is #REF!.
   -1: no room (something would go over the edge). */
int      sh_insert_rows(ShSheet *s, int at, int n);
int      sh_insert_cols(ShSheet *s, int at, int n);
void     sh_delete_rows(ShSheet *s, int at, int n);
void     sh_delete_cols(ShSheet *s, int at, int n);

/* Something copied: it stays as it was, whatever becomes of the book. */
typedef struct ShClip ShClip;
ShClip  *sh_copy(const ShSheet *s, ShRange r);
void     sh_clip_free(ShClip *c);
void     sh_clip_size(const ShClip *c, int *rows, int *cols);
/* Only n of its rows, one under the other (rising numbers, 0 the first):
   without those a filter hides. NULL: a bad number. */
ShClip  *sh_clip_rows(const ShClip *c, const int *row, int n);
/* Put it at row, col, over `area` again and again if that is bigger (NULL:
   once). values: results instead of formulas. */
void     sh_paste(ShSheet *s, int row, int col, const ShRange *area, const ShClip *c, int values, int what);
/* Cut and paste: formulas that mean the cells moved follow them. -1: over
   the edge. */
int      sh_move(ShSheet *from, ShRange r, ShSheet *to, int row, int col);
/* Go on with what is in `from` over `to`, which has it at one end: numbers
   and dates by their steps, "Item 1" by its number, months and weekdays,
   the rest repeated. */
void     sh_fill(ShSheet *s, ShRange from, ShRange to);

/* Sort rows by up to three columns; down[i]: from the largest. header: the
   first row stays. */
void     sh_sort(ShSheet *s, ShRange r, const int *cols, const int *down, int n, int header);

/* A range as text, cells apart by tabs; free() it. And back. */
char    *sh_copy_text(const ShSheet *s, ShRange r);
int      sh_paste_text(ShSheet *s, int row, int col, const char *text, ShRange *where);

/* The next cell with `what` in it after (row, col), row by row, from the
   start again after the end. flags: */
enum { SH_FIND_CASE = 1, SH_FIND_WHOLE = 2, SH_FIND_FORMULAS = 4, SH_FIND_BACK = 8 };
int      sh_find(const ShSheet *s, const char *what, int flags, int *row, int *col);    /* 0, or -1 */
/* Replace it in one cell (what was typed there); how many times. */
int      sh_replace(ShSheet *s, int row, int col, const char *what, const char *with, int flags);

/* ---- Undo ----------------------------------------------------------------------------------- */

/* Changes between begin and end are undone together (they may nest);
   without, each call is one step. */
void     sh_begin(ShBook *b);
void     sh_end(ShBook *b);
int      sh_undo(ShBook *b);                            /* -1: nothing to undo */
int      sh_redo(ShBook *b);
int      sh_can_undo(const ShBook *b);
int      sh_can_redo(const ShBook *b);
void     sh_forget(ShBook *b);                          /* drop all steps (a file was just read) */
unsigned long sh_serial(const ShBook *b);               /* another number after every change */

/* ---- Text ------------------------------------------------------------------------------------- */

/* "B12", "$B$12" with absolute; the column alone with row -1. */
char    *sh_cell_name(int row, int col, int absolute, char out[24]);
int      sh_parse_range(const char *text, ShRange *out);        /* "A1", "A1:B2", "A:A", "3:4"; -1: not one */
/* A number by a format code ("#,##0.00", "yyyy-mm-dd"), as in sh_shown. */
size_t   sh_format(const ShBook *b, double v, const char *format, char *out, size_t n, long *color);
/* Does the format show days, or a time of day? 0: neither. */
enum { SH_DAYS = 1, SH_CLOCK = 2 };
int      sh_format_dates(const char *format);
/* What was typed as a number or date: 1, and the format it suggests ("" for
   none). 0: it is text. */
int      sh_parse_number(const ShBook *b, const char *typed, double *v, char format[96]);
/* Days since 1899-12-30, as cells have dates. */
double   sh_date(int year, int month, int day);
void     sh_date_parts(double v, int *year, int *month, int *day, int *hour, int *minute, int *second);

/* The functions there are: the i-th's name, its arguments in brackets and
   what it is about, in English; NULL: no more. */
const char *sh_function(int i, const char **args, const char **about);

/* ---- Files -------------------------------------------------------------------------------------- */

/* XLSX, ODS or CSV, whatever is in it. NULL: why says. */
ShBook  *sh_open(const char *path, const char *lang, char *why, size_t n);
/* By the name's end: .xlsx, .ods, .csv (the first sheet).
   The old file stays until the new one is complete. -1: failed. */
int      sh_save(ShBook *b, const char *path, char *why, size_t n);
/* (An existing file keeps its mode and owner, and a link stays one.) */
/* What was in the file it came from that we do not have, and saving would
   lose: SH_LOST_*. */
enum {
    SH_LOST_PICTURES = 1, SH_LOST_COMMENTS = 2, SH_LOST_CONDITIONAL = 4, SH_LOST_VALIDATION = 8,
    SH_LOST_PIVOT = 16, SH_LOST_MACROS = 32, SH_LOST_CHARTS = 64, SH_LOST_LINKS = 128, SH_LOST_RICH_TEXT = 256,
    SH_LOST_TABLES = 512, SH_LOST_OTHER = 1024          /* print areas, protection, groups of rows, extensions */
};
unsigned sh_lost(const ShBook *b);

/* ---- CSV --------------------------------------------------------------------------------------- */

/* Read into a new book. separator 0: found out. The text may be UTF-8,
   UTF-16 (with its mark) or Windows-1250/1252 (guessed). numbers 0: all
   cells are text. NULL: why says. */
ShBook  *sh_read_csv(const char *path, const char *lang, int separator, int numbers, char *why, size_t n);
int      sh_write_csv(const ShSheet *s, const char *path, int separator);       /* UTF-8; -1: failed */

#ifdef __cplusplus
}
#endif
#endif
