/*
 * uiform.h - a form, read from a Qt Designer .ui file (the subset LeptOS
 * supports; docs/form_dialog.md has the full reference).
 *
 * uf_load turns the XML into a model: the form's fields (what the user edits;
 * each widget's name is its value's key) and a tree of layouts saying where
 * everything goes. It does no drawing, so the dialog (/bin/formdlg) and the
 * build-time check (mkpack) share it. Designer's pixel geometry is ignored:
 * LeptOS lays the form out from the layout tree itself.
 *
 * Every layout is stored as a grid: a QVBoxLayout is one column, a
 * QHBoxLayout one row, a QFormLayout two columns (label, field).
 *
 * Widgets can refer to fields by name (a palette sets them, a preview shows
 * them, a label shows a list's selected item, a search box filters a list);
 * uf_load resolves and checks those names, so a typo is a load error.
 *
 * A program that builds its form from a template fills it with uf_fill:
 * {{key}} placeholders, by name (docs/form_dialog.md).
 */
#ifndef UIFORM_H
#define UIFORM_H

#include <stddef.h>
#include "xml.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UF_MAX_FIELDS   96
#define UF_MAX_ITEMS    320
#define UF_MAX_LAYOUTS  96
#define UF_MAX_OPTS     1024            /* list and combo items, all together (419 time zones) */

enum uf_kind {
    UF_TEXT,        /* QLineEdit */
    UF_INT,         /* QSpinBox */
    UF_BOOL,        /* QCheckBox */
    UF_CHOICE,      /* QComboBox */
    UF_FONT,        /* QFontComboBox: a button that opens the font dialog */
    UF_COLOR,       /* QLineEdit, leptos=color: a swatch, opens the colour dialog */
    UF_OPEN,        /* QLineEdit, leptos=open:   a path + the Open dialog */
    UF_SAVE,        /* QLineEdit, leptos=save:   a path + the Save dialog */
    UF_FOLDER,      /* QLineEdit, leptos=folder: a path + the folder dialog */
    UF_SLIDER,      /* QSlider (horizontal): a number on a track */
    UF_LIST,        /* QListWidget: its items, or the files of a folder (dynamic `dir`) */
    UF_PALETTE,     /* QFrame, leptos=palette: colour swatches that set other fields (no value) */
    UF_BUTTON,      /* QPushButton: ends the dialog like OK; its value is 1 if it was the one pressed */
    UF_RADIO,       /* QRadioButton: 1 / 0; one of those in the same layout is on */
    UF_MULTILINE,   /* QPlainTextEdit, QTextEdit: text of many lines */
    UF_PROGRESS,    /* QProgressBar: a number from min to max, shown */
};

struct uf_field {
    int kind;
    const char *name;           /* the key in the values / result */
    const char *label;          /* its label (a checkbox's own text; else the form-layout label) */
    const char *text;           /* default text: QLineEdit text, "rrggbb", a path, "" */
    const char *placeholder;    /* QLineEdit placeholderText, or "" */
    const char *filter;         /* file fields: ".txt,.md" or "*" */
    int value;                  /* default: int value, bool 0/1, choice index */
    int min, max, step;         /* QSpinBox, QSlider, QProgressBar */
    int vertical;               /* QSlider orientation Vertical */
    int maxlen;                 /* text fields: at most this many characters */
    int password;               /* QLineEdit echoMode Password */
    int opt0, nopt;             /* QComboBox / QListWidget items: opt[opt0 .. opt0 + nopt) */
    const char *dir;            /* QListWidget dynamic `dir`: list this folder's files (filter: suffixes) */
    int rows;                   /* QListWidget: visible rows (from minimumSize; 0 = automatic) */
    int fill;                   /* QSlider dynamic `color`: the track's colour, or -1 */
    const char *colors;         /* palette: "rrggbb rrggbb ..." */
    int ncolors, columns;       /* palette */
    int target[3], ntarget;     /* palette: the colour field, or the R, G, B number fields */
    int novalue;                /* not saved or returned (a palette) */
    int isdefault;              /* QPushButton `default`: Enter presses it */
    int filters;                /* QLineEdit dynamic `filters`: the list it filters, or -1 */
    int themes;                 /* QComboBox leptos=themes: the installed themes (formdlg
                                   fills the items; the value is a codename) */
    int langs;                  /* QComboBox leptos=languages: the installed languages
                                   (formdlg fills the items; the value is a locale code) */
    int line;
    int width;                  /* QListWidget, QPlainTextEdit: minimumSize's width
                                   (Designer pixels; 0 = automatic) */
};

enum uf_item_type {
    UF_I_FIELD,                 /* .field */
    UF_I_LABEL,                 /* .text (a QLabel) */
    UF_I_GROUP,                 /* .text = the title, .layout = its contents (-1: empty) */
    UF_I_LAYOUT,                /* .layout: a nested layout */
    UF_I_LINE,                  /* a Designer "Line": a separator */
    UF_I_SPACER,                /* a spacer: takes no room here */
    UF_I_PREVIEW,               /* leptos=preview: shows a colour and/or sample text in a font */
    UF_I_IMAGE,                 /* leptos=image: a .bmp (.text = its path, may hold {key}s) */
    UF_I_TABS,                  /* a QTabWidget: .layout holds its pages, .field the
                                   page shown first (currentIndex) */
    UF_I_PAGE,                  /* a tab: .text = its title, .layout = its contents */
};

struct uf_item {
    int type;
    const char *name;           /* its objectName, or "" (a layout, a spacer) */
    int field;
    const char *text;
    int layout;
    int row, col, rowspan, colspan;
    int next;                   /* the next item of the same layout, or -1 */
    int w, h;                   /* minimumSize from Designer (0 = automatic); previews, lists */
    int csrc[3], ncsrc;         /* preview: its colour comes from 1 colour field or R, G, B fields */
    int fsrc;                   /* preview: its font comes from this font/list field, or -1 */
    int fsize;                  /* preview: the sample's pixel size */
    int lsrc;                   /* label/image dynamic `list`: its {key}s come from this
                                   list's selected item, or -1 */
    int wrap;                   /* QLabel wordWrap */
    int line;
};

enum uf_layout_kind { UF_L_FORM, UF_L_GRID, UF_L_VBOX, UF_L_HBOX };

struct uf_layout {
    int kind;
    int first;                  /* its first item, or -1 */
    int rows, cols;
    const char *rowstretch;     /* a grid's, as Designer writes it: "0,1,0"; or NULL */
};

struct uf_form {
    const char *title;
    const char *ok, *cancel;    /* button labels; NULL = no such button (a QDialogButtonBox
                                   with only Close, say: the form's own QPushButtons act) */
    int root;                   /* the top layout */
    struct uf_field  f[UF_MAX_FIELDS];   int nf;
    struct uf_item   it[UF_MAX_ITEMS];   int nit;
    struct uf_layout lay[UF_MAX_LAYOUTS]; int nlay;
    const char      *opt[UF_MAX_OPTS];   int nopt;
    const struct xml_node *optnode[UF_MAX_OPTS];   /* each item's element: its other
                                                      properties (uf_prop) */
    int tab[UF_MAX_FIELDS];              /* the focus order: field indices */
    struct xml_err err;         /* on failure: the line and the message */
    const char *domain;         /* the top widget's dynamic `domain`: the translation
                                   domain of its text (formdlg), or NULL */
    const struct xml_node *xml; /* the <ui> element: what else a program may read
                                   (<connections>, MGF) */
};

/* Parse `buf` (a .ui file's bytes; modified in place, and the form points into
   it) into *f. arena: scratch for the XML tree (64 KiB covers a big form).
   Returns 0, or -1 with f->err set. */
int uf_load(struct uf_form *f, char *buf, size_t len, void *arena, size_t arena_size);

/* A widget's or item's <property name="..."> as text (a string, number,
   bool, ...), or NULL. */
const char *uf_prop(const struct xml_node *n, const char *name);

/* Copy template `tmpl` to `out`, replacing each {{key}} by its value.
   kv: key, value, key, value, ..., NULL. Values go in as they are (escape
   text for XML yourself); an unknown {{key}} is kept, so it shows. Returns
   the length, or -1 if `out` was too small (it is then cut off). */
int uf_fill(char *out, size_t cap, const char *tmpl, const char *const *kv);


#ifdef __cplusplus
}
#endif
#endif
