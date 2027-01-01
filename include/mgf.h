#pragma once

/*
 * mgf.h - LeptOS MGF, the Micro Graphical Framework: windows made of
 * widgets, which draw themselves in the user's theme and call your
 * functions when something happens to them (/lib/libmgf.so).
 *
 *   mgf_init(argc, argv);
 *   MgfWidget *win = mgf_window("Hello", 320, 200, MGF_RESIZABLE);
 *   MgfWidget *col = mgf_vbox(win);
 *   MgfWidget *ok  = mgf_button(col, "&OK");
 *   mgf_on(ok, MGF_CLICKED, on_ok, NULL);
 *   return mgf_run();
 *
 * A widget is a handle (MgfWidget *) into a tree: a window at the root,
 * panels and controls inside it. Each child has a rectangle in its
 * parent's coordinates and is drawn inside it, later children on top of
 * earlier ones. What a widget looks like and how it reacts is its class
 * (MgfClass): a table of functions, which is also how a program makes a
 * widget of its own (mgf_widget_new).
 *
 * MGF runs in the program's one thread: the functions are not to be called
 * from other threads.
 */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MgfWidget MgfWidget;
typedef struct MgfPainter MgfPainter;

typedef struct {
    int x, y, w, h;
} MgfRect;

/* ---- Starting and running ---------------------------------------------- */

/* Read the user's theme and font. Call it first; argc/argv may be 0/NULL. */
void mgf_init(int argc, char **argv);

/* Windows. flags: MGF_RESIZABLE (it can be maximised and resized),
   MGF_DIALOG (only a close box), MGF_MODAL with it (a program that is a
   dialog of the one that started it and waits: gfx_open_modal). The window is shown once mgf_run (or
   mgf_process) first paints it. NULL if no window could be opened. */
#define MGF_RESIZABLE 0x1
#define MGF_DIALOG    0x2
#define MGF_MODAL     0x4
MgfWidget *mgf_window(const char *title, int width, int height, int flags);

/* A notification's window at x, y on the screen (libgfx's toast): no frame,
   above every other window, never given the keyboard (clicks reach it).
   For a notification service: an app shows notifications with gfx_notify. */
MgfWidget *mgf_toast(int x, int y, int width, int height);

/* A window that is never shown: its pixels stay in memory (tests, and
   drawing a widget into an image). */
MgfWidget *mgf_window_offscreen(int width, int height);

/* Its pixels (XRGB, *width per line), as last painted (mgf_repaint). */
const uint32_t *mgf_window_pixels(MgfWidget *window, int *width, int *height);

/* Give a window a new size (its contents are laid out again). An open
   window is shown again at the new size. 0, or -1. */
int mgf_window_resize(MgfWidget *window, int width, int height);

/* Run until every window is closed, or mgf_quit: returns mgf_quit's code
   (0 when the last window closed). */
int mgf_run(void);
void mgf_quit(int code);

/* One round of mgf_run: paint what changed, then wait at most timeout_ms
   for one event and handle it (0: do not wait; -1: until one comes), and
   run the timers that are due. 0 normally, 1 once
   mgf_quit was called or no window is left. For a program with its own
   loop. */
int mgf_process(int timeout_ms);

/* Paint what changed in a window now (mgf_run does it before waiting).
   Returns 1 if anything was painted. */
int mgf_repaint(MgfWidget *window);

/* Close a window (as its close box does, without asking MGF_CLOSE). */
void mgf_close(MgfWidget *window);

/* ---- Timers ------------------------------------------------------------ */

/* Call fn(data) after ms milliseconds; again every ms if repeat. Returns
   the timer's id (> 0), for mgf_timer_stop. */
typedef void (*MgfTimerFn)(void *data);
int  mgf_timer(int ms, int repeat, MgfTimerFn fn, void *data);
void mgf_timer_stop(int id);

/* ---- Signals ----------------------------------------------------------- */

/* What a widget tells: mgf_on(w, MGF_CLICKED, fn, data) calls fn(w, data)
   each time w is clicked. Several functions may listen to one signal; they
   are called in the order they were connected. */
enum mgf_signal {
    MGF_CLICKED = 1,    /* a button was pressed and released over it */
    MGF_CHANGED,        /* its value changed (text, check, selection...) */
    MGF_ACTIVATED,      /* Enter, or a double click (an item) */
    MGF_CLOSE,          /* a window's close box: mgf_cancel keeps it open */
    MGF_RESIZED,        /* its size changed */
    MGF_FOCUS_IN,       /* it got the keyboard focus */
    MGF_FOCUS_OUT,      /* it lost it */
    MGF_DESTROYED,      /* it is about to be destroyed */
    MGF_SORTED,         /* a list's header was clicked: mgf_list_sort_column says how */
    MGF_EXPANDING,      /* a tree item opens: mgf_tree_event_item; fill it now */
    MGF_CONTEXT,        /* a context menu is asked for: a right click, the Menu
                           key or Shift+F10; mgf_context_pos says where */
    MGF_SIGNAL_USER = 100   /* a program's own signals: mgf_emit */
};

typedef void (*MgfHandler)(MgfWidget *w, void *data);

void mgf_on(MgfWidget *w, int signal, MgfHandler fn, void *data);
void mgf_off(MgfWidget *w, int signal, MgfHandler fn, void *data);
/* In an MGF_CONTEXT handler: where it was asked for, in w's coordinates
   (the pointer; for a key, the current row of a list or w's middle). It
   goes to the widget under the pointer (the focused one, for a key), or
   the nearest of its parents that listens for it. A right click in a
   list makes the row under it current first. */
void mgf_context_pos(MgfWidget *w, int *x, int *y);

/* Call w's listeners of signal. Returns 1 if one of them called
   mgf_cancel, 0 otherwise. */
int  mgf_emit(MgfWidget *w, int signal);
/* From inside a listener: undo what the signal announces (MGF_CLOSE). */
void mgf_cancel(MgfWidget *w);

/* ---- Widgets ----------------------------------------------------------- */

/* A plain container: fills itself with the theme's background. */
MgfWidget *mgf_panel(MgfWidget *parent);

void mgf_destroy(MgfWidget *w);         /* it and its children */

void mgf_set_geometry(MgfWidget *w, int x, int y, int width, int height);
MgfRect mgf_geometry(const MgfWidget *w);      /* in its parent's coordinates */
MgfRect mgf_window_rect(const MgfWidget *w);   /* in its window's coordinates */

void mgf_set_visible(MgfWidget *w, int visible);
int  mgf_visible(const MgfWidget *w);           /* it and all its parents */
void mgf_set_enabled(MgfWidget *w, int enabled);
int  mgf_enabled(const MgfWidget *w);           /* it and all its parents */

/* The text a widget shows (a label, a button's caption, a window's title),
   UTF-8; "" if none. mgf_set_text copies it and repaints. */
void        mgf_set_text(MgfWidget *w, const char *text);
const char *mgf_text(const MgfWidget *w);

/* A name, to find it by (and for .ui forms, W6). */
void        mgf_set_name(MgfWidget *w, const char *name);
const char *mgf_name(const MgfWidget *w);
MgfWidget  *mgf_find(MgfWidget *root, const char *name);   /* root or below */

/* A pointer of the program's own. */
void  mgf_set_user(MgfWidget *w, void *user);
void *mgf_user(const MgfWidget *w);

MgfWidget *mgf_parent(const MgfWidget *w);
MgfWidget *mgf_first_child(const MgfWidget *w);
MgfWidget *mgf_next_sibling(const MgfWidget *w);
MgfWidget *mgf_window_of(const MgfWidget *w);   /* its root */

/* The deepest visible widget at (x, y), in w's coordinates: w itself, one
   of its descendants, or NULL if the point is outside w or w is hidden.
   Later children are on top of earlier ones. *lx, *ly (each may be NULL)
   get the point in the found widget's coordinates. */
MgfWidget *mgf_widget_at(MgfWidget *w, int x, int y, int *lx, int *ly);

/* Ask for w to be painted again (all of it, or a rectangle of it, in its
   coordinates). */
void mgf_update(MgfWidget *w);
void mgf_update_rect(MgfWidget *w, int x, int y, int width, int height);

/* The keyboard focus: keys go to the focused widget. */
void       mgf_set_focus(MgfWidget *w);         /* NULL: none */
MgfWidget *mgf_focus(MgfWidget *window);

/* ---- Layouts ----------------------------------------------------------- */

/* A layout is a widget that places its children: a box in a row (hbox) or
   a column (vbox), a grid, or a form (labels and fields in two columns).
   Each child gets its preferred size (mgf_size_hint) along the box, and
   what is left over goes to the children with a stretch factor, in
   proportion to it. Across the box a child fills it, unless aligned.

   A layout made directly in a window fills the window (and so does a
   group box); other children of a window stay where mgf_set_geometry puts
   them. Layouts are redone before the window is next painted, whenever a
   child comes, goes, is hidden or changes its text: mgf_layout does it at
   once. */
MgfWidget *mgf_vbox(MgfWidget *parent);
MgfWidget *mgf_hbox(MgfWidget *parent);
void mgf_set_spacing(MgfWidget *layout, int pixels);    /* between children (default 6) */
void mgf_set_margins(MgfWidget *layout, int pixels);    /* around them (default 8; 0 nested) */

/* An empty widget with stretch 1: in a box, pushes what follows to the
   far end (an OK button to the right). */
MgfWidget *mgf_spacer(MgfWidget *box);

/* A child's share of the space left over (0: none, its preferred size). */
void mgf_set_stretch(MgfWidget *w, int stretch);

/* Across the box (in a grid: across the cell, horizontally). */
enum mgf_align { MGF_ALIGN_FILL, MGF_ALIGN_START, MGF_ALIGN_CENTER, MGF_ALIGN_END };
void mgf_set_align(MgfWidget *w, int align);

/* A grid: each child in a cell (mgf_grid_cell: its row and column, how
   many it spans). A column is as wide as its widest child that spans only
   it; a row as high as its highest. Stretch factors per column and row. */
MgfWidget *mgf_grid(MgfWidget *parent);
void mgf_grid_cell(MgfWidget *child, int row, int col, int rowspan, int colspan);
void mgf_grid_col_stretch(MgfWidget *grid, int col, int stretch);
void mgf_grid_row_stretch(MgfWidget *grid, int row, int stretch);
#define MGF_GRID_MAX 32         /* rows and columns, at most */

/* A form: a grid of two columns, a label and a field on each row; the
   fields' column takes the extra width. field must be a child of form.
   Returns the label. */
MgfWidget *mgf_form(MgfWidget *parent);
MgfWidget *mgf_form_row(MgfWidget *form, const char *label, MgfWidget *field);

/* The size a widget would like: its class's size_hint, or what
   mgf_set_size_hint set (-1 for either: the class's), or its current size. */
void mgf_size_hint(MgfWidget *w, int *width, int *height);
void mgf_set_size_hint(MgfWidget *w, int width, int height);

/* Lay a window out now (it happens anyway before painting). */
void mgf_layout(MgfWidget *window);

/* Split `avail` pixels among n items in a row: each item i gets its
   preferred size pref[i], items are `spacing` apart, and what is left over
   goes to the items with a stretch factor, in proportion to it. Out: each
   item's start (pos[i], from 0) and size (size[i]). Layouts use it for
   their children, grids for columns and rows. */
void mgf_distribute(int n, const int *pref, const int *stretch, int spacing, int avail,
                    int *pos, int *size);

/* ---- Controls ---------------------------------------------------------- */

/* A line of text. An & marks the next letter as its shortcut: Alt and the
   letter go to the label's buddy (the field it names; by default the next
   widget that takes the focus). "&&" is an &. The letter is underlined
   while Alt is held. */
MgfWidget *mgf_label(MgfWidget *parent, const char *text);
void mgf_label_set_buddy(MgfWidget *label, MgfWidget *buddy);
/* Wrap the text at spaces in the label's width, asking for `lines` lines
   of room (0: one line, not wrapped). No & shortcut when wrapped. */
void mgf_label_set_wrap(MgfWidget *label, int lines);

/* A push button: MGF_CLICKED when clicked, or Space or Enter while it has
   the focus. The default button is drawn in the theme's primary colour. */
MgfWidget *mgf_button(MgfWidget *parent, const char *text);
void mgf_button_set_default(MgfWidget *button, int is_default);

/* A check box (MGF_CHANGED when it is ticked or cleared), and a radio
   button: of the radio buttons with the same parent, one is on. */
MgfWidget *mgf_checkbox(MgfWidget *parent, const char *text, int checked);
MgfWidget *mgf_radio(MgfWidget *parent, const char *text);
int  mgf_checked(const MgfWidget *w);
void mgf_set_checked(MgfWidget *w, int checked);

/* Which button Enter clicks (the default) and which Esc clicks (the
   cancel button), when the focused widget does not use the key itself. */
void mgf_button_set_cancel(MgfWidget *button, int is_cancel);

/* A frame with a title: its children are laid out in a column inside. */
MgfWidget *mgf_groupbox(MgfWidget *parent, const char *title);

/* An image from a file (PNG, JPEG, GIF, BMP, WebP...), its own size, drawn
   centred. NULL path: none. mgf_image_set: 0, or libimage's error. */
MgfWidget *mgf_image(MgfWidget *parent, const char *path);
int mgf_image_set(MgfWidget *image, const char *path);

/* A picture the program draws itself and shows again and again: a game, a
   film, a camera. The pixels stay the program's: 0x??RRGGBB (B, G, R,
   unused in memory), stride pixels from one row to the next (0: width),
   and must live until others are set, NULL are set or the widget goes.
   Draw a frame into them, then mgf_stream_show: until then nothing of it
   is seen. (Two buffers: set the one just finished instead, and draw into
   the other.) Draw in the thread that runs MGF, or show a copy. */
MgfWidget *mgf_stream(MgfWidget *parent);
int  mgf_stream_set_pixels(MgfWidget *stream, const uint32_t *pixels, int width, int height,
                           int stride);         /* 0, or -1: a bad size */
void mgf_stream_show(MgfWidget *stream);
/* How it fills the widget: at its own size (cut off if it is bigger), as
   big as it fits with its proportions kept (at the start), or over all of
   it. With MGF_SCALE_SHARP pixels keep their edges instead of being
   smoothed (pixel art, at 2x, 3x...). */
#define MGF_SCALE_NONE  0
#define MGF_SCALE_KEEP  1
#define MGF_SCALE_FILL  2
#define MGF_SCALE_SHARP 0x10
void mgf_stream_set_scale(MgfWidget *stream, int scale);
/* The colour beside the picture (at the start black). */
void mgf_stream_set_border(MgfWidget *stream, uint32_t color);
/* Which pixel of the picture is at (x, y) of the widget (a click); 0 if
   none is. */
int  mgf_stream_at(MgfWidget *stream, int x, int y, int *px, int *py);

/* A line between groups of controls: across a vbox, or down an hbox. */
MgfWidget *mgf_separator(MgfWidget *parent);

/* ---- Input controls ---------------------------------------------------- */

/* A one-line text field (textfield.h: the keys and mouse of every LeptOS
   field, the clipboard). mgf_text / mgf_set_text are its text.
   MGF_CHANGED on each edit; MGF_ACTIVATED on Enter (which then still
   reaches the default button). */
MgfWidget *mgf_lineedit(MgfWidget *parent, const char *text);
void mgf_lineedit_set_password(MgfWidget *edit, int on);    /* stars; no copying */
void mgf_lineedit_set_max(MgfWidget *edit, int chars);      /* 0: as much as fits */
/* Room for a text of so many bytes (1023 without this; it only grows).
   What does not fit is cut off. 0, or -1 without memory. */
int  mgf_lineedit_set_room(MgfWidget *edit, int bytes);
/* Grey text shown while it is empty and not focused ("Search..."). */
void mgf_lineedit_set_placeholder(MgfWidget *edit, const char *text);

/* Text of many lines: typing, Enter, the arrows, Home/End (Ctrl: the whole
   text), Page Up/Down, Shift to select, Ctrl-A/C/X/V, the mouse and the
   wheel. Tab still moves the focus. MGF_CHANGED on each edit. */
MgfWidget *mgf_textedit(MgfWidget *parent, const char *text);
void mgf_textedit_set_readonly(MgfWidget *edit, int on);
/* Lines longer than the box go on below (off: they scroll sideways). */
void mgf_textedit_set_wrap(MgfWidget *edit, int on);
/* The caret at a byte of the text (kept within it, at a character). */
void mgf_textedit_set_caret(MgfWidget *edit, size_t at);

/* A number with arrows: Up/Down or the arrows step it; typing a number
   sets it (on Enter or when the focus leaves). MGF_CHANGED. */
MgfWidget *mgf_spinbox(MgfWidget *parent, int min, int max, int value);

/* A slider: drag the thumb, click the track, or the arrows (Page Up/Down
   by a tenth, Home/End to the ends). MGF_CHANGED. Horizontal, or vertical
   with MGF_VERTICAL. */
#define MGF_VERTICAL 0x1
MgfWidget *mgf_slider(MgfWidget *parent, int min, int max, int value, int flags);
/* The colour of the track up to the thumb (0xRRGGBB; -1: the theme's). */
void mgf_slider_set_color(MgfWidget *slider, int rgb);

/* A progress bar from 0 to max, with the percentage written on it. */
MgfWidget *mgf_progress(MgfWidget *parent, int max);

/* The value of a spin box, slider or progress bar (0 for others).
   mgf_set_value keeps it within the range; MGF_CHANGED if it changed. */
int  mgf_value(const MgfWidget *w);
void mgf_set_value(MgfWidget *w, int value);
void mgf_set_range(MgfWidget *w, int min, int max);

/* ---- Lists ------------------------------------------------------------- */

/* A list box: one column of text, no header. A list view: columns with a
   header (click it to sort, drag its edges to resize), an icon a row.
   Both are "lists": every mgf_list_* call works on either.

   Rows hold their own copies of the text, or come from the program
   (mgf_list_set_virtual: millions of rows; only the ones in view are
   asked for).

   Keys: Up/Down, Page Up/Down, Home/End, a letter (the next row starting
   with it); Shift and Ctrl to select several (mgf_list_set_multi).
   MGF_CHANGED when the current row or the selection changes,
   MGF_ACTIVATED on Enter or a double click, MGF_SORTED on a header click
   (after the list sorted itself; a virtual list sorts its own data). */
MgfWidget *mgf_listbox(MgfWidget *parent);
MgfWidget *mgf_listview(MgfWidget *parent);
/* A column: its title and width in pixels (-1: what is left). */
int  mgf_list_add_column(MgfWidget *list, const char *title, int width);
void mgf_list_set_multi(MgfWidget *list, int on);

/* The rows. mgf_list_add appends one with its first column's text and
   returns its index. Indexes are the rows' order on screen: sorting and
   removing change them. */
int  mgf_list_add(MgfWidget *list, const char *text);
void mgf_list_set_cell(MgfWidget *list, int row, int col, const char *text);
const char *mgf_list_cell(MgfWidget *list, int row, int col);       /* "" if none */
/* A row's icon: width x height RGBA pixels, the program's (kept until the
   row goes or another icon is set). */
void mgf_list_set_icon(MgfWidget *list, int row, const uint8_t *rgba, int width, int height);
void  mgf_list_set_data(MgfWidget *list, int row, void *data);
void *mgf_list_data(MgfWidget *list, int row);
void mgf_list_remove(MgfWidget *list, int row);
void mgf_list_clear(MgfWidget *list);
int  mgf_list_count(MgfWidget *list);

/* The current row (the caret; -1: none) and the selection. Setting the
   current row selects it alone and scrolls to it. */
int  mgf_list_current(MgfWidget *list);
void mgf_list_set_current(MgfWidget *list, int row);
int  mgf_list_selected(MgfWidget *list, int row);
/* The row at (x, y) in the list (-1: none, e.g. below the last one). */
int  mgf_list_row_at(MgfWidget *list, int x, int y);
void mgf_list_select(MgfWidget *list, int row, int on);

/* Sort by a column (descending: 1 for Z to A). Text compares as people
   expect: case aside, numbers by value (mgf_compare_natural). */
void mgf_list_sort(MgfWidget *list, int col, int descending);
int  mgf_list_sort_column(MgfWidget *list, int *descending);       /* -1: unsorted */

/* Rows from the program: rows of them, cell(list, row, col, data) gives
   the text (kept by the program until the next call). */
typedef const char *(*MgfCellFn)(MgfWidget *list, int row, int col, void *data);
void mgf_list_set_virtual(MgfWidget *list, int rows, MgfCellFn cell, void *data);

/* Rows to stand out (unread letters...): strong(list, row, data) is asked
   for each row in view; nonzero: it is written bold. NULL: none. */
typedef int (*MgfStrongFn)(MgfWidget *list, int row, void *data);
void mgf_list_set_strong(MgfWidget *list, MgfStrongFn strong, void *data);

/* An icon at the left of each row's first cell, asked for as the rows are
   shown: RGBA pixels (kept by the program), or NULL. For virtual lists. */
typedef const uint8_t *(*MgfIconFn)(MgfWidget *list, int row, int *width, int *height, void *data);
void mgf_list_set_icons(MgfWidget *list, MgfIconFn icon, void *data);

/* Compare two texts as a person would sort them: letters case and accents
   aside (Latin ones), a run of digits by its value ("file2" before "file10"). <0, 0 or >0. */
int  mgf_compare_natural(const char *a, const char *b);

/* A combo box: a button that drops a list down to choose from. mgf_text
   is the chosen item's text. MGF_CHANGED when the choice changes. */
MgfWidget *mgf_combobox(MgfWidget *parent);
int  mgf_combo_add(MgfWidget *combo, const char *text);
void mgf_combo_clear(MgfWidget *combo);
int  mgf_combo_count(MgfWidget *combo);
int  mgf_combo_current(MgfWidget *combo);               /* -1: none */
void mgf_combo_set_current(MgfWidget *combo, int index);
int  mgf_combo_is_open(MgfWidget *combo);

/* ---- Trees ------------------------------------------------------------- */

/* Items in a hierarchy, opened and closed with the arrows (Left/Right),
   a click on the mark or a double click. MGF_CHANGED when the current
   item changes; MGF_ACTIVATED on Enter or a double click on a leaf;
   MGF_EXPANDING before an item opens (fill in its children then: lazy
   trees, like folders). */
typedef struct MgfTreeItem MgfTreeItem;
MgfWidget *mgf_tree(MgfWidget *parent);
/* An item under parent (NULL: at the top), last of its siblings. */
MgfTreeItem *mgf_tree_add(MgfWidget *tree, MgfTreeItem *parent, const char *text);
void mgf_tree_remove(MgfWidget *tree, MgfTreeItem *item);   /* and its children */
void mgf_tree_clear(MgfWidget *tree);
const char *mgf_tree_text(MgfTreeItem *item);
void mgf_tree_set_text(MgfWidget *tree, MgfTreeItem *item, const char *text);
void  mgf_tree_set_data(MgfTreeItem *item, void *data);
void *mgf_tree_data(MgfTreeItem *item);
void mgf_tree_set_icon(MgfWidget *tree, MgfTreeItem *item, const uint8_t *rgba, int width,
                       int height);
/* Show the mark that opens it before it has children (a folder not read
   yet: MGF_EXPANDING fills it). */
void mgf_tree_set_expandable(MgfTreeItem *item, int on);
void mgf_tree_expand(MgfWidget *tree, MgfTreeItem *item, int open);
int  mgf_tree_expanded(MgfTreeItem *item);
MgfTreeItem *mgf_tree_parent(MgfTreeItem *item);
MgfTreeItem *mgf_tree_first_child(MgfWidget *tree, MgfTreeItem *item);   /* item NULL: the top */
MgfTreeItem *mgf_tree_next_sibling(MgfTreeItem *item);
MgfTreeItem *mgf_tree_current(MgfWidget *tree);
void mgf_tree_set_current(MgfWidget *tree, MgfTreeItem *item);      /* opens its parents */
/* The item an MGF_EXPANDING is about. */
MgfTreeItem *mgf_tree_event_item(MgfWidget *tree);
/* Sort an item's children (NULL: the top), mgf_compare_natural. */
void mgf_tree_sort(MgfWidget *tree, MgfTreeItem *item);

/* ---- Scroll area -------------------------------------------------------- */

/* A view on a widget bigger than the room it has: scroll bars appear when
   it does not fit. mgf_scrollarea_set_widget moves `content` into it (any
   widget; a layout is given its preferred size, at least the view's). */
MgfWidget *mgf_scrollarea(MgfWidget *parent);
void mgf_scrollarea_set_widget(MgfWidget *area, MgfWidget *content);
void mgf_scrollarea_scroll_to(MgfWidget *area, int x, int y);
void mgf_scrollarea_offset(MgfWidget *area, int *x, int *y);

/* ---- Menus ------------------------------------------------------------- */

/* A menu: items (text with an & for its letter, a shortcut shown on the
   right, a function called when it is chosen), separators, submenus.
   Shown from a menu bar or as a context menu, in a popup window. */
typedef struct MgfMenu MgfMenu;
typedef struct MgfMenuItem MgfMenuItem;
typedef void (*MgfMenuFn)(MgfMenuItem *item, void *data);

MgfMenu *mgf_menu_new(void);
/* A menu given to a menu bar or a submenu item is freed with it; free
   the others (context menus) yourself, when no longer shown. */
void mgf_menu_free(MgfMenu *menu);
/* shortcut: "Ctrl+S", "Shift+F5"... (mgf_parse_shortcut) or NULL. In a
   menu bar's menus it also works while the menu is closed. */
MgfMenuItem *mgf_menu_add(MgfMenu *menu, const char *text, const char *shortcut, MgfMenuFn fn,
                          void *data);
MgfMenuItem *mgf_menu_add_submenu(MgfMenu *menu, const char *text, MgfMenu *submenu);
void mgf_menu_add_separator(MgfMenu *menu);
void mgf_menu_item_set_enabled(MgfMenuItem *item, int on);
/* A check mark: a checkable item flips it each time it is chosen. */
void mgf_menu_item_set_checkable(MgfMenuItem *item, int on);
void mgf_menu_item_set_checked(MgfMenuItem *item, int on);
int  mgf_menu_item_checked(const MgfMenuItem *item);
const char *mgf_menu_item_text(const MgfMenuItem *item);
/* Pop a menu up (a context menu) at (x, y) in widget w. */
void mgf_menu_popup(MgfMenu *menu, MgfWidget *w, int x, int y);

/* A window's menu bar, across its top. Alt and a title's letter, or F10,
   opens a menu; Left/Right go from one to the next. */
MgfWidget *mgf_menubar(MgfWidget *window);
void mgf_menubar_add(MgfWidget *menubar, const char *title, MgfMenu *menu);

/* The top popup window (a dropped-down list, a menu), NULL if none: for
   tests, which feed it input like any window. */
MgfWidget *mgf_popup_top(void);

/* ---- Shortcuts ---------------------------------------------------------- */

/* A key with its modifiers, as text: "Ctrl+Shift+S", "Alt+F4", "Del". */
typedef struct {
    int mods;               /* MGF_MOD_* */
    uint32_t ch;            /* a letter or digit, lower case (0: a named key) */
    int scancode;           /* a named key's scancode (0: a letter or digit) */
    int extended;           /* 1: an extended key (the arrows, Home, Del...) */
} MgfKeyCombo;

/* Read a shortcut's text. 0, or -1 if it is not one. */
int mgf_parse_shortcut(const char *text, MgfKeyCombo *out);
/* Call fn(window, data) when the keys are pressed in the window (and the
   focused widget did not use them). -1 if keys is not a shortcut. */
int mgf_shortcut(MgfWidget *window, const char *keys, MgfHandler fn, void *data);

/* ---- The window's frame ------------------------------------------------- */

/* A toolbar under the menu bar: buttons with an icon (RGBA, the
   program's) and/or text. A tool button sends MGF_CLICKED. */
MgfWidget *mgf_toolbar(MgfWidget *window);
MgfWidget *mgf_toolbar_add(MgfWidget *toolbar, const char *text, const uint8_t *rgba, int width,
                           int height);
void mgf_toolbar_add_separator(MgfWidget *toolbar);

/* A status bar across the bottom: a message on the left; widgets made in
   it go to its right. */
MgfWidget *mgf_statusbar(MgfWidget *window);
void mgf_statusbar_message(MgfWidget *statusbar, const char *text);

/* Tabs: pages, one shown at a time. mgf_tabs_add returns the page, a
   column (a vbox) to fill. Ctrl+Tab and Ctrl+Page Up/Down change page;
   Alt and a title's letter goes to it. MGF_CHANGED. */
MgfWidget *mgf_tabs(MgfWidget *parent);
MgfWidget *mgf_tabs_add(MgfWidget *tabs, const char *title);
int  mgf_tabs_current(MgfWidget *tabs);
void mgf_tabs_set_current(MgfWidget *tabs, int index);

/* Two panes side by side (or one above the other, MGF_VERTICAL) with a
   bar between them to drag: its first two children. mgf_splitter_pos is
   the first pane's width (height); -1 until laid out. MGF_CHANGED. Hide
   one pane (mgf_set_visible) and the other takes all of it. */
MgfWidget *mgf_splitter(MgfWidget *parent, int flags);
void mgf_splitter_set_pos(MgfWidget *splitter, int pos);
int  mgf_splitter_pos(MgfWidget *splitter);

/* ---- Dialogs ------------------------------------------------------------ */

/* A dialog window of owner's (a window). mgf_dialog_run shows it and
   waits, the other windows taking no input, until mgf_dialog_done; it
   returns the result given there. The dialog stays open: read its fields,
   then mgf_close it. Its close box is mgf_dialog_done(dialog, 0). */
MgfWidget *mgf_dialog(MgfWidget *owner, const char *title, int width, int height);
int  mgf_dialog_run(MgfWidget *dialog);
void mgf_dialog_done(MgfWidget *dialog, int result);
/* OK and/or Cancel at the right end of a new row in parent: OK is the
   default button (done 1), Cancel the cancel button (done 0). */
#define MGF_OK     0x1
#define MGF_CANCEL 0x2
MgfWidget *mgf_dialog_buttons(MgfWidget *dialog, MgfWidget *parent, int which);

/* The system's dialogs (libgfx's: each waits for its answer). window is
   the one asking. startdir NULL: the user's home; when saving it may end
   in a file name to offer. */
int  mgf_open_file(MgfWidget *window, const char *filter, const char *startdir, char *out,
                   size_t size);                    /* 0: chosen, 1: cancelled */
int  mgf_save_file(MgfWidget *window, const char *filter, const char *startdir, char *out,
                   size_t size);
int  mgf_pick_folder(MgfWidget *window, const char *startdir, char *out, size_t size);
/* level "info", "warning" or "error"; buttons "ok", "okcancel", "yesno":
   0 for OK/Yes, 1 for Cancel/No. */
int  mgf_message(MgfWidget *window, const char *level, const char *buttons, const char *text);
int  mgf_input(MgfWidget *window, const char *prompt, const char *initial, char *out,
               size_t size);                        /* 0: OK, 1: cancelled */
/* The colour dialog (0xRRGGBB) and the font dialog (a font file's path;
   filter: which fonts, ".ttf" for TrueType only; NULL all). 0: chosen. */
int  mgf_pick_color(MgfWidget *window, uint32_t rgb, uint32_t *out);
int  mgf_pick_font(MgfWidget *window, const char *filter, char *out, size_t size);

/* ---- Qt Designer forms ------------------------------------------------- */

/* A .ui file (docs/form_dialog.md: the widgets it may hold), built as MGF
   widgets inside parent. ui: the file's path, or its XML (text starting
   with '<'). Each field's control is named as the field (mgf_ui_widget,
   mgf_find), and so is every other named widget. NULL on failure:
   mgf_ui_error says why and on which line (0: none). The MgfUi lives as
   long as the form's widgets. */
typedef struct MgfUi MgfUi;
MgfUi      *mgf_ui_load(MgfWidget *parent, const char *ui);
const char *mgf_ui_error(int *line);
MgfWidget  *mgf_ui_root(MgfUi *ui);             /* the form's top layout */
MgfWidget  *mgf_ui_widget(MgfUi *ui, const char *name);
const char *mgf_ui_title(MgfUi *ui);            /* windowTitle, translated */

/* A dialog of a form: its title, its size, the button box's OK / Cancel
   (mgf_dialog_run returns 1 / 0). MGF_UI_BUTTONS_END: the form's
   QPushButtons end it too (result 1), and the one pressed reads "1" (as in
   /bin/formdlg). MGF_UI_MODAL: MGF_MODAL's window. *out: the form. NULL on failure (mgf_ui_error). */
#define MGF_UI_BUTTONS_END 0x1
#define MGF_UI_MODAL       0x2
MgfWidget *mgf_ui_dialog(MgfWidget *owner, const char *ui, int flags, MgfUi **out);

/* Handlers by name, as Qt names them: on_<objectName>_<signal>, e.g.
   on_save_clicked, on_size_valueChanged, on_files_activated; and slots of
   the form's own that Designer's signal/slot editor connected (the slot's
   name). The table ends with { NULL, NULL }; returns how many it
   connected. */
typedef struct { const char *name; MgfHandler fn; } MgfUiHandler;
int mgf_ui_connect(MgfUi *ui, const MgfUiHandler *handlers, void *data);
/* Qt's signal names as MGF's (clicked: MGF_CLICKED; toggled, valueChanged,
   textChanged...: MGF_CHANGED; activated, returnPressed...: MGF_ACTIVATED),
   -1 if unknown. mgf_ui_split_handler: "on_<widget>_<signal>" into the
   widget's name (out) and the signal; -1 if it is not such a name. */
int mgf_ui_signal(const char *name, size_t length);
int mgf_ui_split_handler(const char *handler, char *widget, size_t size);

/* Values as text, by field name, as formdlg saves them: a number, 1/0, a
   choice's item, "rrggbb", a path. -1: no such field. mgf_ui_values: every
   field as name=value lines. A values file keeps one line a field (many
   lines written with \n); saving keeps its other lines. */
int mgf_ui_get(MgfUi *ui, const char *name, char *out, size_t size);
int mgf_ui_set(MgfUi *ui, const char *name, const char *value);
int mgf_ui_values(MgfUi *ui, char *out, size_t size);
int mgf_ui_load_values(MgfUi *ui, const char *path);
int mgf_ui_save_values(MgfUi *ui, const char *path);

/* ---- The keyboard ------------------------------------------------------ */

/* Tab moves the focus to the next widget that takes it, Shift-Tab to the
   one before, in the order the widgets were made (depth first), round to
   the start again. mgf_focus_next is that order: the next focusable,
   visible, enabled widget after `from` (or before it, backward), or NULL
   if the window has none. from NULL: from the start (or the end). */
MgfWidget *mgf_focus_next(MgfWidget *window, MgfWidget *from, int backward);

/* The shortcut letter an & marks in a text, lower case (0: none). */
uint32_t mgf_mnemonic(const char *text);

/* ---- Making a widget of one's own -------------------------------------- */

enum mgf_event_type {
    MGF_EV_PRESS = 1,   /* a mouse button went down (button: 1 left, 2 right, 3 middle) */
    MGF_EV_RELEASE,     /* and up (it goes to the widget it went down on) */
    MGF_EV_MOVE,        /* the pointer moved over it (or while pressed on it) */
    MGF_EV_WHEEL,       /* wheel: notches, positive towards the user */
    MGF_EV_ENTER,       /* the pointer came over it */
    MGF_EV_LEAVE,       /* and left */
    MGF_EV_KEY,         /* a key, to the focused widget */
    MGF_EV_FOCUS_IN,
    MGF_EV_FOCUS_OUT
};

#define MGF_MOD_SHIFT 0x01      /* the same bits as INPUT_MOD_* */
#define MGF_MOD_CTRL  0x02
#define MGF_MOD_ALT   0x04

typedef struct {
    int type;               /* MGF_EV_* */
    int x, y;               /* the pointer, in the widget's coordinates */
    int button;             /* PRESS, RELEASE: which */
    int buttons;            /* the buttons held: bit 0 left, 1 right, 2 middle */
    int wheel;              /* WHEEL */
    int scancode;           /* KEY: PC scancode set 1 (0x1C Enter, 0x01 Esc...) */
    int extended;           /* KEY: an E0 key (the arrows, Insert, Delete...) */
    int pressed;            /* KEY: 1 down (or repeating), 0 up */
    int mods;               /* MGF_MOD_*: held at the time */
    char text[8];           /* KEY: what it typed, UTF-8 ("" for none) */
    uint32_t ch;            /* KEY: the same as a code point (0: none) */
} MgfEvent;

/* A widget's class: its size and functions, any of which may be NULL.
   priv_size bytes of zeroed memory come with each widget (mgf_priv). */
typedef struct MgfClass {
    const char *name;                       /* "button", "myclock"... */
    size_t priv_size;
    void (*init)(MgfWidget *w);             /* after it is made */
    void (*destroy)(MgfWidget *w);          /* before its memory goes */
    void (*paint)(MgfWidget *w, MgfPainter *p);
    /* An event; return 1 if it was used, 0 to pass it to the parent
       (keys, the wheel and unused presses go up the tree). */
    int  (*event)(MgfWidget *w, const MgfEvent *ev);
    /* The size it would like (for layouts, W2). */
    void (*size_hint)(MgfWidget *w, int *width, int *height);
    /* Place its children after its size changed (layouts, W2). */
    void (*layout)(MgfWidget *w);
    /* mgf_set_text set its text (an edit takes it into its buffer). */
    void (*text_changed)(MgfWidget *w);
} MgfClass;

/* Widget flags a class may set (mgf_set_flags). */
#define MGF_FOCUSABLE 0x01      /* a click gives it the focus */

MgfWidget      *mgf_widget_new(MgfWidget *parent, const MgfClass *cls);
const MgfClass *mgf_class(const MgfWidget *w);
void           *mgf_priv(const MgfWidget *w);
void            mgf_set_flags(MgfWidget *w, int flags, int on);
/* State for painting: the pointer is over it, a button is held on it, it
   has the focus. */
int mgf_hovered(const MgfWidget *w);
int mgf_pressed(const MgfWidget *w);
int mgf_focused(const MgfWidget *w);

/* ---- Painting ---------------------------------------------------------- */

/* Inside a class's paint: coordinates are the widget's own (0, 0 is its
   top-left); nothing is drawn outside the part being painted. */
int  mgf_paint_width(const MgfPainter *p);      /* the widget's size */
int  mgf_paint_height(const MgfPainter *p);
void mgf_paint_fill(MgfPainter *p, int x, int y, int width, int height, uint32_t color);
void mgf_paint_frame(MgfPainter *p, int x, int y, int width, int height, int thickness,
                     uint32_t color);
/* Text at x, y (its top-left), in the user's font; returns its width. */
int  mgf_paint_text(MgfPainter *p, int x, int y, const char *s, uint32_t color);
/* A push button in the theme's way. flags: MGF_BUTTON_*. */
#define MGF_BUTTON_PRIMARY  0x1     /* the default button */
#define MGF_BUTTON_PRESSED  0x2     /* held down */
#define MGF_BUTTON_DISABLED 0x4     /* greyed */
void mgf_paint_button(MgfPainter *p, int x, int y, int width, int height, const char *label,
                      int flags);
/* RGBA pixels (sw x sh), scaled to width x height and blended over. */
void mgf_paint_rgba(MgfPainter *p, int x, int y, int width, int height, const uint8_t *rgba,
                    int sw, int sh);
/* Fade a rectangle halfway towards the background (a disabled look). */
void mgf_paint_fade(MgfPainter *p, int x, int y, int width, int height);
/* Draw with libgfx (gfx.h: fonts of your own, TrueType, pixels) inside a
   class's paint: begin gives a window of the part being painted, holding
   what is there; add *dx, *dy to the widget's coordinates. end puts it
   back. NULL: nothing to draw now (and no end). */
struct gfx_window;
struct gfx_window *mgf_paint_gfx_begin(MgfPainter *p, struct gfx_window *scratch, int *dx,
                                       int *dy);
void mgf_paint_gfx_end(MgfPainter *p);

/* Text size in the user's font. */
int mgf_text_width(const char *s);
int mgf_text_height(void);

/* The theme's colours (0xRRGGBB): the background, text, a text field... */
enum mgf_color {
    MGF_COLOR_BG, MGF_COLOR_TEXT, MGF_COLOR_DIM, MGF_COLOR_FIELD, MGF_COLOR_SEL,
    MGF_COLOR_ONSEL, MGF_COLOR_INK, MGF_COLOR_STRIP, MGF_COLOR_RULE, MGF_COLOR_PRIMARY,
    MGF_COLOR_PRIMARY_TEXT, MGF_COLOR_BUTTON, MGF_COLOR_BUTTON_TEXT, MGF_COLOR_CARET
};
uint32_t mgf_color(int which);

/* ---- Tests ------------------------------------------------------------- */

/* Feed a window input as the display would: a mouse event (kind 0 move,
   1 press, 2 release, 3 wheel; buttons held; wheel notches) at x, y in the
   window, or a key. */
void mgf_feed_mouse(MgfWidget *window, int kind, int x, int y, int buttons, int wheel);
void mgf_feed_key(MgfWidget *window, int scancode, int extended, int pressed, int mods,
                  const char *text);

#ifdef __cplusplus
}
#endif
