/*
 * mock_mgf.c - a stand-in for LeptOS's libmgf, on Linux, to test the
 * qjs:mgf binding (quickjs-mgf.c) under AddressSanitizer: run_tests.sh.
 *
 * Not MGF: no drawing, no input. It keeps a widget tree, signals (called in
 * the order connected, as MGF does), texts, values, lists, trees, menus,
 * timers on a virtual clock, dialogs, and a toy "form" loader, enough for
 * the binding's ownership and lifetime paths. Test hooks: feeding a window
 * the key text "choose:N" chooses item N of the menu last popped up (or of
 * the menu bar's first menu).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mgf.h"

#define X(name) static const MgfClass c_##name = { #name };
X(window) X(vbox) X(hbox) X(grid) X(form) X(panel) X(groupbox) X(label) X(button)
X(checkbox) X(radio) X(lineedit) X(textedit) X(spinbox) X(slider) X(progress) X(image)
X(separator) X(spacer) X(list) X(combobox) X(tree) X(tabs) X(scrollarea) X(splitter)
X(menubar) X(toolbar) X(statusbar) X(toolbutton)
#undef X

typedef struct Listener {
    struct Listener *next;
    int signal;
    MgfHandler fn;
    void *data;
} Listener;

struct MgfTreeItem {
    char *text;
    MgfTreeItem *parent, *first, *next;
    void *data;
    int expanded, expandable;
};

struct MgfMenuItem {
    char text[64];
    MgfMenuFn fn;
    void *data;
    int checkable, checked, enabled;
};

struct MgfMenu {
    MgfMenuItem items[32];
    int n;
    MgfMenu *subs[8];
    int nsubs;
};

struct MgfWidget {
    const MgfClass *cls;
    char *text, *name;
    MgfWidget *parent, *first, *next;
    Listener *ls;
    int visible, enabled, checked, value, min, max, cancelled, dialog_done, dialog_result;
    MgfRect g;
    char *rows[64][4];
    int nrows, current, ncols;
    int virt_rows;
    MgfCellFn cell;
    void *cell_data;
    char *items[32];
    int nitems;
    MgfTreeItem *top, *event_item;
    MgfMenu *menus[8];
    int nmenus;
    int is_window;
};

static MgfWidget *windows[64];
static int nwindows, quit_flag, quit_code;
static MgfMenu *popped;
static long now_ms;
int mock_alive;                     /* widgets alive: run_tests checks it */

/* ---- widgets ---- */

static MgfWidget *new_widget(MgfWidget *parent, const MgfClass *cls, const char *text)
{
    MgfWidget *w = calloc(1, sizeof(*w));
    w->cls = cls;
    w->text = strdup(text ? text : "");
    w->visible = w->enabled = 1;
    w->max = 100;
    w->current = -1;
    w->parent = parent;
    if (parent) {
        MgfWidget **pp = &parent->first;
        while (*pp)
            pp = &(*pp)->next;
        *pp = w;
    }
    mock_alive++;
    return w;
}

void mgf_on(MgfWidget *w, int signal, MgfHandler fn, void *data)
{
    Listener **pl = &w->ls, *l = calloc(1, sizeof(*l));
    l->signal = signal;
    l->fn = fn;
    l->data = data;
    while (*pl)
        pl = &(*pl)->next;
    *pl = l;
}

void mgf_off(MgfWidget *w, int signal, MgfHandler fn, void *data)
{
    Listener **pl, *l;
    for (pl = &w->ls; (l = *pl); pl = &l->next) {
        if (l->signal == signal && l->fn == fn && l->data == data) {
            *pl = l->next;
            free(l);
            return;
        }
    }
}

int mgf_emit(MgfWidget *w, int signal)
{
    /* a snapshot: listeners may come and go while it runs */
    struct { MgfHandler fn; void *data; } snap[64];
    int n = 0, i;
    Listener *l;
    for (l = w->ls; l && n < 64; l = l->next)
        if (l->signal == signal) {
            snap[n].fn = l->fn;
            snap[n].data = l->data;
            n++;
        }
    w->cancelled = 0;
    for (i = 0; i < n; i++) {
        for (l = w->ls; l; l = l->next)
            if (l->signal == signal && l->fn == snap[i].fn && l->data == snap[i].data)
                break;
        if (l)
            snap[i].fn(w, snap[i].data);
    }
    return w->cancelled;
}

void mgf_cancel(MgfWidget *w) { w->cancelled = 1; }

static void tree_free(MgfTreeItem *it)
{
    MgfTreeItem *c, *n;
    for (c = it->first; c; c = n) {
        n = c->next;
        tree_free(c);
    }
    free(it->text);
    free(it);
}

static void menu_free(MgfMenu *m)
{
    int i;
    for (i = 0; i < m->nsubs; i++)
        menu_free(m->subs[i]);
    if (popped == m)
        popped = NULL;
    free(m);
}

void mgf_destroy(MgfWidget *w)
{
    MgfWidget *c, *n, **pp;
    Listener *l, *ln;
    int i, j;
    mgf_emit(w, MGF_DESTROYED);
    for (c = w->first; c; c = n) {
        n = c->next;
        c->parent = NULL;
        mgf_destroy(c);
    }
    if (w->parent) {
        for (pp = &w->parent->first; *pp; pp = &(*pp)->next)
            if (*pp == w) {
                *pp = w->next;
                break;
            }
    }
    for (i = 0; i < nwindows; i++)
        if (windows[i] == w) {
            windows[i] = windows[--nwindows];
            break;
        }
    for (l = w->ls; l; l = ln) {
        ln = l->next;
        free(l);
    }
    for (i = 0; i < w->nrows; i++)
        for (j = 0; j < 4; j++)
            free(w->rows[i][j]);
    for (i = 0; i < w->nitems; i++)
        free(w->items[i]);
    if (w->top)
        tree_free(w->top);
    for (i = 0; i < w->nmenus; i++)
        menu_free(w->menus[i]);
    free(w->text);
    free(w->name);
    memset(w, 0xAB, sizeof(*w));
    free(w);
    mock_alive--;
}

void mgf_init(int argc, char **argv) { (void)argc; (void)argv; }

MgfWidget *mgf_window(const char *title, int width, int height, int flags)
{
    MgfWidget *w = new_widget(NULL, &c_window, title);
    (void)flags;
    w->is_window = 1;
    w->g.w = width;
    w->g.h = height;
    windows[nwindows++] = w;
    return w;
}
MgfWidget *mgf_toast(int x, int y, int width, int height) { (void)x; (void)y; return mgf_window("", width, height, 0); }
MgfWidget *mgf_window_offscreen(int width, int height) { return mgf_window("", width, height, 0); }
static uint32_t pixels[4];
const uint32_t *mgf_window_pixels(MgfWidget *window, int *width, int *height)
{
    (void)window;
    *width = 2;
    *height = 2;
    pixels[0] = 0x112233;
    return pixels;
}
int mgf_window_resize(MgfWidget *window, int width, int height)
{
    window->g.w = width;
    window->g.h = height;
    mgf_emit(window, MGF_RESIZED);
    return 0;
}

/* ---- timers and the loop ---- */

typedef struct Tm {
    struct Tm *next;
    int id, ms, repeat;
    long due;
    MgfTimerFn fn;
    void *data;
} Tm;
static Tm *timers;
static int next_timer = 1;

int mgf_timer(int ms, int repeat, MgfTimerFn fn, void *data)
{
    Tm *t = calloc(1, sizeof(*t));
    t->id = next_timer++;
    t->ms = ms;
    t->repeat = repeat;
    t->due = now_ms + ms;
    t->fn = fn;
    t->data = data;
    t->next = timers;
    timers = t;
    return t->id;
}

void mgf_timer_stop(int id)
{
    Tm **pt, *t;
    for (pt = &timers; (t = *pt); pt = &t->next)
        if (t->id == id) {
            *pt = t->next;
            free(t);
            return;
        }
}

/* Fire the timer due first. 0 if there is none. */
static int fire_one(void)
{
    Tm *t, *first = NULL;
    int id;
    for (t = timers; t; t = t->next)
        if (!first || t->due < first->due)
            first = t;
    if (!first)
        return 0;
    now_ms = first->due;
    id = first->id;
    if (first->repeat) {
        first->due = now_ms + (first->ms > 0 ? first->ms : 1);
        first->fn(first->data);
    } else {
        MgfTimerFn fn = first->fn;
        void *data = first->data;
        mgf_timer_stop(id);
        fn(data);
    }
    return 1;
}

int mgf_run(void)
{
    while (!quit_flag && nwindows > 0) {
        if (!fire_one()) {
            fprintf(stderr, "mock: windows left and no timers: stopping\n");
            return -1;
        }
    }
    if (!quit_flag)
        return 0;                       /* the last window closed */
    quit_flag = 0;
    return quit_code;
}
void mgf_quit(int code) { quit_flag = 1; quit_code = code; }
int mgf_process(int timeout_ms)
{
    (void)timeout_ms;
    if (quit_flag || nwindows == 0) {
        quit_flag = 0;
        return 1;
    }
    fire_one();
    return quit_flag || nwindows == 0;
}
int mgf_repaint(MgfWidget *window) { (void)window; return 1; }
void mgf_close(MgfWidget *window) { mgf_destroy(window); }

/* ---- every widget ---- */

MgfWidget *mgf_panel(MgfWidget *parent) { return new_widget(parent, &c_panel, NULL); }
void mgf_set_geometry(MgfWidget *w, int x, int y, int width, int height) { w->g = (MgfRect){ x, y, width, height }; }
MgfRect mgf_geometry(const MgfWidget *w) { return w->g; }
MgfRect mgf_window_rect(const MgfWidget *w) { return w->g; }
void mgf_set_visible(MgfWidget *w, int visible) { w->visible = visible; }
int mgf_visible(const MgfWidget *w) { return w->visible; }
void mgf_set_enabled(MgfWidget *w, int enabled) { w->enabled = enabled; }
int mgf_enabled(const MgfWidget *w) { return w->enabled; }
void mgf_set_text(MgfWidget *w, const char *text)
{
    free(w->text);
    w->text = strdup(text);
    if (w->cls == &c_lineedit || w->cls == &c_textedit)
        mgf_emit(w, MGF_CHANGED);
}
const char *mgf_text(const MgfWidget *w)
{
    if (w->cls == &c_combobox && w->current >= 0)
        return w->items[w->current];
    return w->text;
}
void mgf_set_name(MgfWidget *w, const char *name) { free(w->name); w->name = strdup(name); }
const char *mgf_name(const MgfWidget *w) { return w->name ? w->name : ""; }
MgfWidget *mgf_find(MgfWidget *root, const char *name)
{
    MgfWidget *c, *f;
    if (root->name && !strcmp(root->name, name))
        return root;
    for (c = root->first; c; c = c->next)
        if ((f = mgf_find(c, name)))
            return f;
    return NULL;
}
static void *the_user;
void mgf_set_user(MgfWidget *w, void *user) { (void)w; the_user = user; }
void *mgf_user(const MgfWidget *w) { (void)w; return the_user; }
MgfWidget *mgf_parent(const MgfWidget *w) { return w->parent; }
MgfWidget *mgf_first_child(const MgfWidget *w) { return w->first; }
MgfWidget *mgf_next_sibling(const MgfWidget *w) { return w->next; }
MgfWidget *mgf_window_of(const MgfWidget *w)
{
    while (w->parent)
        w = w->parent;
    return (MgfWidget *)w;
}
MgfWidget *mgf_widget_at(MgfWidget *w, int x, int y, int *lx, int *ly)
{
    if (lx) *lx = x;
    if (ly) *ly = y;
    return w->first ? w->first : w;
}
void mgf_update(MgfWidget *w) { (void)w; }
void mgf_update_rect(MgfWidget *w, int x, int y, int width, int height) { (void)w; (void)x; (void)y; (void)width; (void)height; }
static MgfWidget *the_focus;
void mgf_set_focus(MgfWidget *w) { the_focus = w; if (w) mgf_emit(w, MGF_FOCUS_IN); }
MgfWidget *mgf_focus(MgfWidget *window) { (void)window; return the_focus; }

/* ---- layouts ---- */

MgfWidget *mgf_vbox(MgfWidget *parent) { return new_widget(parent, &c_vbox, NULL); }
MgfWidget *mgf_hbox(MgfWidget *parent) { return new_widget(parent, &c_hbox, NULL); }
void mgf_set_spacing(MgfWidget *layout, int pixels) { (void)layout; (void)pixels; }
void mgf_set_margins(MgfWidget *layout, int pixels) { (void)layout; (void)pixels; }
MgfWidget *mgf_spacer(MgfWidget *box) { return new_widget(box, &c_spacer, NULL); }
void mgf_set_stretch(MgfWidget *w, int stretch) { (void)w; (void)stretch; }
void mgf_set_align(MgfWidget *w, int align) { (void)w; (void)align; }
MgfWidget *mgf_grid(MgfWidget *parent) { return new_widget(parent, &c_grid, NULL); }
void mgf_grid_cell(MgfWidget *child, int row, int col, int rowspan, int colspan) { (void)child; (void)row; (void)col; (void)rowspan; (void)colspan; }
void mgf_grid_col_stretch(MgfWidget *grid, int col, int stretch) { (void)grid; (void)col; (void)stretch; }
void mgf_grid_row_stretch(MgfWidget *grid, int row, int stretch) { (void)grid; (void)row; (void)stretch; }
MgfWidget *mgf_form(MgfWidget *parent) { return new_widget(parent, &c_form, NULL); }
MgfWidget *mgf_form_row(MgfWidget *form, const char *label, MgfWidget *field) { (void)field; return new_widget(form, &c_label, label); }
void mgf_size_hint(MgfWidget *w, int *width, int *height) { *width = w->g.w ? w->g.w : 10; *height = 20; }
void mgf_set_size_hint(MgfWidget *w, int width, int height) { w->g.w = width; w->g.h = height; }
void mgf_layout(MgfWidget *window) { (void)window; }

/* ---- controls ---- */

MgfWidget *mgf_label(MgfWidget *parent, const char *text) { return new_widget(parent, &c_label, text); }
void mgf_label_set_buddy(MgfWidget *label, MgfWidget *buddy) { (void)label; (void)buddy; }
void mgf_label_set_wrap(MgfWidget *label, int lines) { (void)label; (void)lines; }
MgfWidget *mgf_button(MgfWidget *parent, const char *text) { return new_widget(parent, &c_button, text); }
void mgf_button_set_default(MgfWidget *button, int is_default) { (void)button; (void)is_default; }
MgfWidget *mgf_checkbox(MgfWidget *parent, const char *text, int checked)
{
    MgfWidget *w = new_widget(parent, &c_checkbox, text);
    w->checked = checked;
    return w;
}
MgfWidget *mgf_radio(MgfWidget *parent, const char *text) { return new_widget(parent, &c_radio, text); }
int mgf_checked(const MgfWidget *w) { return w->checked; }
void mgf_set_checked(MgfWidget *w, int checked)
{
    if (w->checked != !!checked) {
        w->checked = !!checked;
        mgf_emit(w, MGF_CHANGED);
    }
}
void mgf_button_set_cancel(MgfWidget *button, int is_cancel) { (void)button; (void)is_cancel; }
MgfWidget *mgf_groupbox(MgfWidget *parent, const char *title) { return new_widget(parent, &c_groupbox, title); }
MgfWidget *mgf_image(MgfWidget *parent, const char *path) { return new_widget(parent, &c_image, path); }
int mgf_image_set(MgfWidget *image, const char *path) { (void)image; return path && strstr(path, "missing") ? 2 : 0; }
MgfWidget *mgf_separator(MgfWidget *parent) { return new_widget(parent, &c_separator, NULL); }
MgfWidget *mgf_lineedit(MgfWidget *parent, const char *text) { return new_widget(parent, &c_lineedit, text); }
void mgf_lineedit_set_password(MgfWidget *edit, int on) { (void)edit; (void)on; }
void mgf_lineedit_set_max(MgfWidget *edit, int chars) { (void)edit; (void)chars; }
void mgf_lineedit_set_placeholder(MgfWidget *edit, const char *text) { (void)edit; (void)text; }
MgfWidget *mgf_textedit(MgfWidget *parent, const char *text) { return new_widget(parent, &c_textedit, text); }
void mgf_textedit_set_readonly(MgfWidget *edit, int on) { (void)edit; (void)on; }
static MgfWidget *ranged(MgfWidget *w, int min, int max, int value)
{
    w->min = min;
    w->max = max;
    w->value = value < min ? min : value > max ? max : value;
    return w;
}
MgfWidget *mgf_spinbox(MgfWidget *parent, int min, int max, int value) { return ranged(new_widget(parent, &c_spinbox, NULL), min, max, value); }
MgfWidget *mgf_slider(MgfWidget *parent, int min, int max, int value, int flags) { (void)flags; return ranged(new_widget(parent, &c_slider, NULL), min, max, value); }
void mgf_slider_set_color(MgfWidget *slider, int rgb) { (void)slider; (void)rgb; }
MgfWidget *mgf_progress(MgfWidget *parent, int max) { return ranged(new_widget(parent, &c_progress, NULL), 0, max, 0); }
int mgf_value(const MgfWidget *w) { return w->value; }
void mgf_set_value(MgfWidget *w, int value)
{
    value = value < w->min ? w->min : value > w->max ? w->max : value;
    if (value != w->value) {
        w->value = value;
        mgf_emit(w, MGF_CHANGED);
    }
}
void mgf_set_range(MgfWidget *w, int min, int max) { w->min = min; w->max = max; mgf_set_value(w, w->value); }

/* ---- lists ---- */

MgfWidget *mgf_listbox(MgfWidget *parent) { return new_widget(parent, &c_list, NULL); }
MgfWidget *mgf_listview(MgfWidget *parent) { return new_widget(parent, &c_list, NULL); }
int mgf_list_add_column(MgfWidget *list, const char *title, int width) { (void)title; (void)width; return list->ncols++; }
void mgf_list_set_multi(MgfWidget *list, int on) { (void)list; (void)on; }
int mgf_list_add(MgfWidget *list, const char *text)
{
    if (list->nrows == 64)
        return -1;
    list->rows[list->nrows][0] = strdup(text);
    return list->nrows++;
}
void mgf_list_set_cell(MgfWidget *list, int row, int col, const char *text)
{
    if (row < 0 || row >= list->nrows || col < 0 || col > 3)
        return;
    free(list->rows[row][col]);
    list->rows[row][col] = strdup(text);
}
const char *mgf_list_cell(MgfWidget *list, int row, int col)
{
    if (list->cell)
        return list->cell(list, row, col, list->cell_data);
    if (row < 0 || row >= list->nrows || col < 0 || col > 3 || !list->rows[row][col])
        return "";
    return list->rows[row][col];
}
void mgf_list_set_icon(MgfWidget *list, int row, const uint8_t *rgba, int width, int height)
{
    volatile uint8_t x = rgba[width * height * 4 - 1];  /* ASan: all of it readable */
    (void)list; (void)row; (void)x;
}
void mgf_list_set_data(MgfWidget *list, int row, void *data) { (void)list; (void)row; (void)data; }
void *mgf_list_data(MgfWidget *list, int row) { (void)list; (void)row; return NULL; }
void mgf_list_remove(MgfWidget *list, int row)
{
    int j;
    if (row < 0 || row >= list->nrows)
        return;
    for (j = 0; j < 4; j++)
        free(list->rows[row][j]);
    memmove(list->rows[row], list->rows[row + 1], sizeof(list->rows[0]) * (list->nrows - row - 1));
    list->nrows--;
    if (list->current >= list->nrows) {
        list->current = list->nrows - 1;
        mgf_emit(list, MGF_CHANGED);
    }
}
void mgf_list_clear(MgfWidget *list)
{
    while (list->nrows)
        mgf_list_remove(list, list->nrows - 1);
}
int mgf_list_count(MgfWidget *list) { return list->cell ? list->virt_rows : list->nrows; }
int mgf_list_current(MgfWidget *list) { return list->current; }
void mgf_list_set_current(MgfWidget *list, int row)
{
    if (row != list->current) {
        list->current = row;
        mgf_emit(list, MGF_CHANGED);
    }
}
int mgf_list_selected(MgfWidget *list, int row) { return row == list->current; }
int mgf_list_row_at(MgfWidget *list, int x, int y) { (void)x; return y / 20 < list->nrows ? y / 20 : -1; }
void mgf_list_select(MgfWidget *list, int row, int on) { if (on) mgf_list_set_current(list, row); }
void mgf_list_sort(MgfWidget *list, int col, int descending) { (void)list; (void)col; (void)descending; }
int mgf_list_sort_column(MgfWidget *list, int *descending) { (void)list; *descending = 0; return -1; }
void mgf_list_set_virtual(MgfWidget *list, int rows, MgfCellFn cell, void *data)
{
    list->virt_rows = rows;
    list->cell = cell;
    list->cell_data = data;
}
int mgf_compare_natural(const char *a, const char *b) { return strcmp(a, b); }

MgfWidget *mgf_combobox(MgfWidget *parent) { return new_widget(parent, &c_combobox, NULL); }
int mgf_combo_add(MgfWidget *combo, const char *text)
{
    combo->items[combo->nitems] = strdup(text);
    if (combo->current < 0)
        combo->current = 0;
    return combo->nitems++;
}
void mgf_combo_clear(MgfWidget *combo)
{
    while (combo->nitems)
        free(combo->items[--combo->nitems]);
    combo->current = -1;
}
int mgf_combo_count(MgfWidget *combo) { return combo->nitems; }
int mgf_combo_current(MgfWidget *combo) { return combo->current; }
void mgf_combo_set_current(MgfWidget *combo, int index)
{
    if (index != combo->current && index < combo->nitems) {
        combo->current = index;
        mgf_emit(combo, MGF_CHANGED);
    }
}
int mgf_combo_is_open(MgfWidget *combo) { (void)combo; return 0; }

/* ---- trees ---- */

MgfWidget *mgf_tree(MgfWidget *parent)
{
    MgfWidget *w = new_widget(parent, &c_tree, NULL);
    w->top = calloc(1, sizeof(MgfTreeItem));
    return w;
}
MgfTreeItem *mgf_tree_add(MgfWidget *tree, MgfTreeItem *parent, const char *text)
{
    MgfTreeItem *it = calloc(1, sizeof(*it)), **pp;
    if (!parent)
        parent = tree->top;
    it->text = strdup(text);
    it->parent = parent;
    for (pp = &parent->first; *pp; pp = &(*pp)->next)
        ;
    *pp = it;
    return it;
}
void mgf_tree_remove(MgfWidget *tree, MgfTreeItem *item)
{
    MgfTreeItem **pp;
    (void)tree;
    for (pp = &item->parent->first; *pp; pp = &(*pp)->next)
        if (*pp == item) {
            *pp = item->next;
            break;
        }
    tree_free(item);
}
void mgf_tree_clear(MgfWidget *tree)
{
    MgfTreeItem *c, *n;
    for (c = tree->top->first; c; c = n) {
        n = c->next;
        tree_free(c);
    }
    tree->top->first = NULL;
}
const char *mgf_tree_text(MgfTreeItem *item) { return item->text; }
void mgf_tree_set_text(MgfWidget *tree, MgfTreeItem *item, const char *text) { (void)tree; free(item->text); item->text = strdup(text); }
void mgf_tree_set_data(MgfTreeItem *item, void *data) { item->data = data; }
void *mgf_tree_data(MgfTreeItem *item) { return item->data; }
void mgf_tree_set_icon(MgfWidget *tree, MgfTreeItem *item, const uint8_t *rgba, int width, int height)
{
    volatile uint8_t x = rgba[width * height * 4 - 1];
    (void)tree; (void)item; (void)x;
}
void mgf_tree_set_expandable(MgfTreeItem *item, int on) { item->expandable = on; }
void mgf_tree_expand(MgfWidget *tree, MgfTreeItem *item, int open)
{
    if (open && !item->expanded) {
        tree->event_item = item;
        mgf_emit(tree, MGF_EXPANDING);
        tree->event_item = NULL;
    }
    item->expanded = open;
}
int mgf_tree_expanded(MgfTreeItem *item) { return item->expanded; }
MgfTreeItem *mgf_tree_parent(MgfTreeItem *item) { return item->parent && item->parent->parent ? item->parent : NULL; }
MgfTreeItem *mgf_tree_first_child(MgfWidget *tree, MgfTreeItem *item) { return (item ? item : tree->top)->first; }
MgfTreeItem *mgf_tree_next_sibling(MgfTreeItem *item) { return item->next; }
static MgfTreeItem *tree_cur;
MgfTreeItem *mgf_tree_current(MgfWidget *tree) { (void)tree; return tree_cur; }
void mgf_tree_set_current(MgfWidget *tree, MgfTreeItem *item) { tree_cur = item; mgf_emit(tree, MGF_CHANGED); }
MgfTreeItem *mgf_tree_event_item(MgfWidget *tree) { return tree->event_item; }
void mgf_tree_sort(MgfWidget *tree, MgfTreeItem *item) { (void)tree; (void)item; }

/* ---- scroll area, frame ---- */

MgfWidget *mgf_scrollarea(MgfWidget *parent) { return new_widget(parent, &c_scrollarea, NULL); }
void mgf_scrollarea_set_widget(MgfWidget *area, MgfWidget *content) { (void)area; (void)content; }
void mgf_scrollarea_scroll_to(MgfWidget *area, int x, int y) { area->g.x = x; area->g.y = y; }
void mgf_scrollarea_offset(MgfWidget *area, int *x, int *y) { *x = area->g.x; *y = area->g.y; }

MgfMenu *mgf_menu_new(void) { return calloc(1, sizeof(MgfMenu)); }
void mgf_menu_free(MgfMenu *menu) { menu_free(menu); }
MgfMenuItem *mgf_menu_add(MgfMenu *menu, const char *text, const char *shortcut, MgfMenuFn fn, void *data)
{
    MgfMenuItem *it = &menu->items[menu->n++];
    (void)shortcut;
    snprintf(it->text, sizeof(it->text), "%s", text);
    it->fn = fn;
    it->data = data;
    it->enabled = 1;
    return it;
}
MgfMenuItem *mgf_menu_add_submenu(MgfMenu *menu, const char *text, MgfMenu *submenu)
{
    MgfMenuItem *it = mgf_menu_add(menu, text, NULL, NULL, NULL);
    menu->subs[menu->nsubs++] = submenu;
    return it;
}
void mgf_menu_add_separator(MgfMenu *menu) { (void)menu; }
void mgf_menu_item_set_enabled(MgfMenuItem *item, int on) { item->enabled = on; }
void mgf_menu_item_set_checkable(MgfMenuItem *item, int on) { item->checkable = on; }
void mgf_menu_item_set_checked(MgfMenuItem *item, int on) { item->checked = on; }
int mgf_menu_item_checked(const MgfMenuItem *item) { return item->checked; }
const char *mgf_menu_item_text(const MgfMenuItem *item) { return item->text; }
void mgf_menu_popup(MgfMenu *menu, MgfWidget *w, int x, int y) { (void)w; (void)x; (void)y; popped = menu; }
MgfWidget *mgf_menubar(MgfWidget *window) { return new_widget(window, &c_menubar, NULL); }
void mgf_menubar_add(MgfWidget *menubar, const char *title, MgfMenu *menu) { (void)title; menubar->menus[menubar->nmenus++] = menu; }
MgfWidget *mgf_popup_top(void) { return NULL; }

int mgf_parse_shortcut(const char *text, MgfKeyCombo *out) { (void)out; return strchr(text, '+') || strlen(text) <= 3 ? 0 : -1; }
int mgf_shortcut(MgfWidget *window, const char *keys, MgfHandler fn, void *data)
{
    MgfKeyCombo k;
    if (mgf_parse_shortcut(keys, &k) < 0)
        return -1;
    mgf_on(window, 1000, fn, data);     /* fed as the key text "shortcut" */
    return 0;
}

MgfWidget *mgf_toolbar(MgfWidget *window) { return new_widget(window, &c_toolbar, NULL); }
MgfWidget *mgf_toolbar_add(MgfWidget *toolbar, const char *text, const uint8_t *rgba, int width, int height)
{
    if (rgba) {
        volatile uint8_t x = rgba[width * height * 4 - 1];
        (void)x;
    }
    return new_widget(toolbar, &c_toolbutton, text);
}
void mgf_toolbar_add_separator(MgfWidget *toolbar) { (void)toolbar; }
MgfWidget *mgf_statusbar(MgfWidget *window) { return new_widget(window, &c_statusbar, NULL); }
void mgf_statusbar_message(MgfWidget *statusbar, const char *text) { free(statusbar->text); statusbar->text = strdup(text); }
MgfWidget *mgf_tabs(MgfWidget *parent) { return new_widget(parent, &c_tabs, NULL); }
MgfWidget *mgf_tabs_add(MgfWidget *tabs, const char *title)
{
    if (tabs->current < 0)
        tabs->current = 0;
    return new_widget(tabs, &c_vbox, title);
}
int mgf_tabs_current(MgfWidget *tabs) { return tabs->current; }
void mgf_tabs_set_current(MgfWidget *tabs, int index) { tabs->current = index; mgf_emit(tabs, MGF_CHANGED); }
MgfWidget *mgf_splitter(MgfWidget *parent, int flags) { (void)flags; MgfWidget *w = new_widget(parent, &c_splitter, NULL); w->value = -1; return w; }
void mgf_splitter_set_pos(MgfWidget *splitter, int pos) { splitter->value = pos; }
int mgf_splitter_pos(MgfWidget *splitter) { return splitter->value; }

/* ---- dialogs ---- */

MgfWidget *mgf_dialog(MgfWidget *owner, const char *title, int width, int height)
{
    (void)owner;
    return mgf_window(title, width, height, MGF_DIALOG);
}
int mgf_dialog_run(MgfWidget *dialog)
{
    dialog->dialog_done = 0;
    while (!dialog->dialog_done) {
        if (!fire_one()) {
            fprintf(stderr, "mock: dialog running and no timers: stopping\n");
            return -1;
        }
    }
    return dialog->dialog_result;
}
void mgf_dialog_done(MgfWidget *dialog, int result) { dialog->dialog_done = 1; dialog->dialog_result = result; }
MgfWidget *mgf_dialog_buttons(MgfWidget *dialog, MgfWidget *parent, int which)
{
    MgfWidget *row = mgf_hbox(parent);
    (void)dialog;
    if (which & MGF_OK)
        mgf_button(row, "OK");
    if (which & MGF_CANCEL)
        mgf_button(row, "Cancel");
    return row;
}
static int copy_out(const char *s, char *out, size_t size) { snprintf(out, size, "%s", s); return 0; }
int mgf_open_file(MgfWidget *window, const char *filter, const char *startdir, char *out, size_t size) { (void)window; (void)filter; (void)startdir; return copy_out("/home/jack/a.txt", out, size); }
int mgf_save_file(MgfWidget *window, const char *filter, const char *startdir, char *out, size_t size) { (void)window; (void)filter; (void)startdir; (void)out; (void)size; return 1; }
int mgf_pick_folder(MgfWidget *window, const char *startdir, char *out, size_t size) { (void)window; return copy_out(startdir ? startdir : "/", out, size); }
int mgf_message(MgfWidget *window, const char *level, const char *buttons, const char *text) { (void)window; (void)level; (void)text; return strcmp(buttons, "yesno") ? 0 : 1; }
int mgf_input(MgfWidget *window, const char *prompt, const char *initial, char *out, size_t size) { (void)window; (void)prompt; return copy_out(initial, out, size); }
int mgf_pick_color(MgfWidget *window, uint32_t rgb, uint32_t *out) { (void)window; *out = rgb ^ 0xFFFFFF; return 0; }
int mgf_pick_font(MgfWidget *window, const char *filter, char *out, size_t size) { (void)window; (void)filter; (void)out; (void)size; return 1; }

/* ---- forms: "<mock n=N>" makes N buttons b0..bN-1 in a vbox ---- */

struct MgfUi {
    MgfWidget *root;
};
static const char *ui_err = "";
static void ui_free(MgfWidget *w, void *data) { (void)w; free(data); }
MgfUi *mgf_ui_load(MgfWidget *parent, const char *ui)
{
    MgfUi *u;
    int n, i;
    char name[16];
    if (sscanf(ui, "<mock n=%d>", &n) != 1) {
        ui_err = "mock: not a form";
        return NULL;
    }
    u = calloc(1, sizeof(*u));
    u->root = mgf_vbox(parent);
    for (i = 0; i < n; i++) {
        snprintf(name, sizeof(name), "b%d", i);
        mgf_set_name(mgf_button(u->root, name), name);
    }
    mgf_on(u->root, MGF_DESTROYED, ui_free, u);     /* it lives with its widgets */
    return u;
}
const char *mgf_ui_error(int *line) { *line = 3; return ui_err; }
MgfWidget *mgf_ui_root(MgfUi *ui) { return ui->root; }
MgfWidget *mgf_ui_widget(MgfUi *ui, const char *name) { return mgf_find(ui->root, name); }
const char *mgf_ui_title(MgfUi *ui) { (void)ui; return "Mock form"; }
MgfWidget *mgf_ui_dialog(MgfWidget *owner, const char *ui, int flags, MgfUi **out)
{
    MgfWidget *d = mgf_dialog(owner, "Mock", 100, 100);
    (void)flags;
    *out = mgf_ui_load(d, ui);
    if (!*out) {
        mgf_destroy(d);
        return NULL;
    }
    return d;
}
int mgf_ui_signal(const char *name, size_t length)
{
    if (length == 7 && !strncmp(name, "clicked", 7)) return MGF_CLICKED;
    if (length == 7 && !strncmp(name, "toggled", 7)) return MGF_CHANGED;
    if (length == 12 && !strncmp(name, "valueChanged", 12)) return MGF_CHANGED;
    if (length == 11 && !strncmp(name, "textChanged", 11)) return MGF_CHANGED;
    if (length == 13 && !strncmp(name, "returnPressed", 13)) return MGF_ACTIVATED;
    return -1;
}
int mgf_ui_split_handler(const char *handler, char *widget, size_t size)
{
    const char *us;
    if (strncmp(handler, "on_", 3))
        return -1;
    us = strrchr(handler, '_');
    if (us <= handler + 3 || (size_t)(us - handler - 3) >= size)
        return -1;
    memcpy(widget, handler + 3, us - handler - 3);
    widget[us - handler - 3] = 0;
    return mgf_ui_signal(us + 1, strlen(us + 1));
}
int mgf_ui_connect(MgfUi *ui, const MgfUiHandler *handlers, void *data)
{
    int n = 0, sig;
    char name[64];
    MgfWidget *w;
    for (; handlers->name; handlers++) {
        sig = mgf_ui_split_handler(handlers->name, name, sizeof(name));
        if (sig < 0 || !(w = mgf_find(ui->root, name)))
            continue;
        mgf_on(w, sig, handlers->fn, data);
        n++;
    }
    return n;
}
int mgf_ui_get(MgfUi *ui, const char *name, char *out, size_t size)
{
    MgfWidget *w = mgf_find(ui->root, name);
    if (!w)
        return -1;
    snprintf(out, size, "%s", w->text);
    return 0;
}
int mgf_ui_set(MgfUi *ui, const char *name, const char *value)
{
    MgfWidget *w = mgf_find(ui->root, name);
    if (!w)
        return -1;
    mgf_set_text(w, value);
    return 0;
}
int mgf_ui_values(MgfUi *ui, char *out, size_t size)
{
    MgfWidget *c;
    size_t len = 0;
    out[0] = 0;
    for (c = ui->root->first; c && len < size; c = c->next)
        len += snprintf(out + len, size - len, "%s=%s\n", c->name, c->text);
    return (int)len;
}
int mgf_ui_load_values(MgfUi *ui, const char *path) { (void)ui; (void)path; return -1; }
int mgf_ui_save_values(MgfUi *ui, const char *path) { (void)ui; (void)path; return -1; }

/* ---- the rest ---- */

MgfWidget *mgf_focus_next(MgfWidget *window, MgfWidget *from, int backward) { (void)from; (void)backward; return window->first; }
uint32_t mgf_mnemonic(const char *text) { const char *a = strchr(text, '&'); return a ? (uint32_t)a[1] : 0; }
void mgf_context_pos(MgfWidget *w, int *x, int *y) { (void)w; *x = 5; *y = 45; }
const MgfClass *mgf_class(const MgfWidget *w) { return w->cls; }
int mgf_hovered(const MgfWidget *w) { (void)w; return 0; }
int mgf_pressed(const MgfWidget *w) { (void)w; return 0; }
int mgf_focused(const MgfWidget *w) { return w == the_focus; }
int mgf_text_width(const char *s) { return (int)strlen(s) * 7; }
int mgf_text_height(void) { return 16; }
uint32_t mgf_color(int which) { return 0x101010u * (uint32_t)which; }
void mgf_feed_mouse(MgfWidget *window, int kind, int x, int y, int buttons, int wheel) { (void)window; (void)kind; (void)x; (void)y; (void)buttons; (void)wheel; }
void mgf_feed_key(MgfWidget *window, int scancode, int extended, int pressed, int mods, const char *text)
{
    int n;
    (void)scancode; (void)extended; (void)pressed; (void)mods;
    if (sscanf(text, "choose:%d", &n) == 1) {
        MgfMenu *m = popped ? popped : NULL;
        MgfWidget *c;
        for (c = window->first; !m && c; c = c->next)
            if (c->cls == &c_menubar && c->nmenus)
                m = c->menus[0];
        if (m && n < m->n && m->items[n].fn) {
            if (m->items[n].checkable)
                m->items[n].checked = !m->items[n].checked;
            m->items[n].fn(&m->items[n], m->items[n].data);
        }
    } else if (!strcmp(text, "shortcut")) {
        mgf_emit(window, 1000);
    }
}
