/*
 * myapp - a notepad for LeptOS on MGF, LeptOS's widgets (libmgf.so), made
 * from the devkit's c-mgf template: a menu bar, a text editor, a status
 * bar, the system's file dialogs, and a question before unsaved work is
 * lost. It shows the shape of every MGF program (devkit docs/mgf.md):
 *
 *   mgf_init, a window, widgets made inside their parents, handlers
 *   connected to signals (mgf_on) and menu items, then mgf_run.
 *
 * Layout is done for you: a vbox puts its children one above the other,
 * the editor stretches to take the room that is left. The look, the
 * keys (Tab, Alt and the underlined letters, the shortcuts) and the
 * theme come from MGF.
 *
 * Its text is marked for translation: _("..."). make pot collects it into
 * locale/myapp.pot; a translation, locale/<lang>.po, goes into the pack,
 * and the user's language picks it (devkit docs/c-apps.md).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libintl.h>
#include <mgf.h>
#include <lept/keepfile.h>

#define _(s) gettext(s)

static MgfWidget *win, *editor, *status;
static char filename[512];              /* "" while it has no file */
static int modified;
static int loading;                     /* setting the text ourselves */

/* The status bar: the file's name, a * while it is not saved, the size. */
static void show_status(void)
{
    char line[600];
    const char *name = filename[0] ? strrchr(filename, '/') + 1 : _("Untitled");
    snprintf(line, sizeof line, "%s%s   %zu %s", modified ? "*" : "", name,
             strlen(mgf_text(editor)), _("bytes"));
    mgf_statusbar_message(status, line);
}

static void set_text(const char *text)
{
    loading = 1;
    mgf_set_text(editor, text);
    loading = 0;
    modified = 0;
    show_status();
}

/* Unsaved work: ask before it goes. 1 to go on. */
static int may_discard(void)
{
    return !modified ||
           mgf_message(win, "warning", "yesno", _("The text is not saved. Discard it?")) == 0;
}

/* Written beside the old file, which it replaces when it is complete
   (<lept/keepfile.h>): a full disk or a power cut leaves the old one. */
static int save_to(const char *path)
{
    char real[PATH_MAX], part[PATH_MAX];
    if (keep_begin(path, real, part) != 0) return -1;
    FILE *f = fopen(part, "wb");
    if (!f) return -1;
    const char *t = mgf_text(editor);
    size_t n = strlen(t);
    int ok = fwrite(t, 1, n, f) == n;
    if (fclose(f) != 0) ok = 0;
    if (!ok) {
        remove(part);
        return -1;
    }
    if (keep_end(part, real) != 0) return -1;
    snprintf(filename, sizeof filename, "%s", path);
    modified = 0;
    show_status();
    return 0;
}

/* ---- The menus' items ----------------------------------------------------- */

static void on_new(MgfMenuItem *item, void *data)
{
    (void)item; (void)data;
    if (!may_discard()) return;
    filename[0] = '\0';
    set_text("");
}

static void on_open(MgfMenuItem *item, void *data)
{
    (void)item; (void)data;
    char path[512];
    if (!may_discard() || mgf_open_file(win, ".txt,*", NULL, path, sizeof path) != 0) return;
    FILE *f = fopen(path, "rb");
    char *buf = NULL;
    long size = -1;
    if (f && fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) >= 0 && fseek(f, 0, SEEK_SET) == 0 &&
        (buf = malloc((size_t)size + 1)) != NULL)
        buf[fread(buf, 1, (size_t)size, f)] = '\0';
    if (f) fclose(f);
    if (!buf) {
        mgf_message(win, "error", "ok", _("The file could not be read."));
        return;
    }
    snprintf(filename, sizeof filename, "%s", path);
    set_text(buf);
    free(buf);
}

static void on_save_as(MgfMenuItem *item, void *data)
{
    (void)item; (void)data;
    char path[512];
    if (mgf_save_file(win, ".txt,*", NULL, path, sizeof path) != 0) return;
    if (save_to(path) != 0) mgf_message(win, "error", "ok", _("The file could not be saved."));
}

static void on_save(MgfMenuItem *item, void *data)
{
    if (!filename[0]) { on_save_as(item, data); return; }
    if (save_to(filename) != 0) mgf_message(win, "error", "ok", _("The file could not be saved."));
}

static void on_quit(MgfMenuItem *item, void *data)
{
    (void)item; (void)data;
    if (may_discard()) mgf_close(win);  /* mgf_close does not ask */
}

static void on_about(MgfMenuItem *item, void *data)
{
    (void)item; (void)data;
    mgf_message(win, "info", "ok", _("My App: a notepad made with MGF."));
}

/* ---- Signals ------------------------------------------------------------------ */

static void on_edited(MgfWidget *w, void *data)
{
    (void)w; (void)data;
    if (loading) return;
    modified = 1;
    show_status();
}

/* The close box (or Quit): mgf_cancel keeps the window open. */
static void on_close(MgfWidget *w, void *data)
{
    (void)data;
    if (!may_discard()) mgf_cancel(w);
}

int main(int argc, char **argv)
{
    /* The translations in the pack (/apps/<name>/locale), in the user's
       language. */
    bindtextdomain("myapp", "/apps/myapp/locale");
    textdomain("myapp");

    mgf_init(argc, argv);
    win = mgf_window(_("My App"), 560, 400, MGF_RESIZABLE);
    if (!win) {
        fprintf(stderr, "myapp: no display\n");
        return 1;
    }

    /* The menu bar goes across the top by itself; the rest is a column. */
    MgfWidget *bar = mgf_menubar(win);
    MgfWidget *col = mgf_vbox(win);
    mgf_set_margins(col, 0);
    editor = mgf_textedit(col, "");
    mgf_set_stretch(editor, 1);         /* it takes the room */
    status = mgf_statusbar(win);

    MgfMenu *file = mgf_menu_new();
    mgf_menu_add(file, _("&New"), "Ctrl+N", on_new, NULL);
    mgf_menu_add(file, _("&Open..."), "Ctrl+O", on_open, NULL);
    mgf_menu_add(file, _("&Save"), "Ctrl+S", on_save, NULL);
    mgf_menu_add(file, _("Save &As..."), NULL, on_save_as, NULL);
    mgf_menu_add_separator(file);
    mgf_menu_add(file, _("&Quit"), "Ctrl+Q", on_quit, NULL);
    mgf_menubar_add(bar, _("&File"), file);
    MgfMenu *help = mgf_menu_new();
    mgf_menu_add(help, _("&About"), NULL, on_about, NULL);
    mgf_menubar_add(bar, _("&Help"), help);

    mgf_on(editor, MGF_CHANGED, on_edited, NULL);
    mgf_on(win, MGF_CLOSE, on_close, NULL);

    show_status();
    mgf_set_focus(editor);
    return mgf_run();                   /* until the window closes */
}
