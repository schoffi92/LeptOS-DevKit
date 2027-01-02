/*
 * software - the window of the LeptOS Software Center, on MGF.
 *
 * It shows the sources' lists and what is installed (store.c reads them);
 * everything it does, scpt does for it: "scpt --plain ..." runs beside the
 * window, its output goes to the log at the bottom, and its questions
 * ("@ask") are asked here.
 */
#include "store.h"

#include <errno.h>
#include <fcntl.h>
#include <libintl.h>
#include <locale.h>
#include <mgf.h>
#include <signal.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define _(s) gettext(s)
#define N_(s) s
#define SCPT "/apps/software/bin/scpt"

const char *program = "software";
extern char **environ;

static MgfWidget *win, *tabs, *bar, *logview, *busy;
static MgfWidget *search, *category, *apps, *about, *install, *local, *remove_b, *undo, *details;
static MgfWidget *updates, *update_all, *update_os, *git_log;
static MgfWidget *sources, *src_remove, *src_switch, *src_key, *src_build, *checking;
static MgfWidget *refresh_b, *stop_b;

/* ---- What there is ---------------------------------------------------------- */

static struct source *src;
static cJSON **ix;
static int nsrc;

struct row { int at; const cJSON *app; cJSON *rec; char id[80]; };      /* app NULL: only installed */
static struct row rows[4000];
static int nrows, filling;

static void log_text(const char *s)
{
    static char all[20000];
    size_t n = strlen(all), k = strlen(s);
    if (k >= sizeof all / 2)
        s += k - sizeof all / 2, k = sizeof all / 2;
    if (n + k + 1 > sizeof all) {
        memmove(all, all + n - sizeof all / 3, sizeof all / 3 + 1);
        n = strlen(all);
    }
    memcpy(all + n, s, k + 1);
    mgf_set_text(logview, all);
    mgf_textedit_set_caret(logview, n + k);     /* the newest line in sight */
}

static void load(void)
{
    static char names[1000][32];
    char why[300], line[400];
    for (int i = 0; i < nrows; i++)
        cJSON_Delete(rows[i].rec);
    for (int i = 0; i < nsrc; i++)
        cJSON_Delete(ix[i]);
    free(ix);
    free(src);
    nrows = 0;
    nsrc = source_list(&src);
    ix = must(calloc((size_t)nsrc + 1, sizeof *ix));
    const char *home = getenv("HOME");
    for (int i = 0; i < nsrc; i++) {
        const cJSON *a;
        if (!src[i].on || strcmp(src[i].type, "packs"))
            continue;
        ix[i] = index_load(&src[i], path("%s/.cache/software/%s/index.json", home ? home : "", src[i].name), NULL, why,
                           sizeof why);
        if (!ix[i]) {
            snprintf(line, sizeof line, "%s: %s\n", src[i].name, why);
            log_text(line);
        }
        cJSON_ArrayForEach(a, cJSON_GetObjectItemCaseSensitive(ix[i], "apps")) {
            if (nrows == 3000)
                break;
            struct row *r = &rows[nrows++];
            r->at = i;
            r->app = a;
            r->rec = installed_now(text_of(a, "name"));
            if (strcmp(text_of(r->rec, "source"), src[i].name)) {
                cJSON_Delete(r->rec);
                r->rec = NULL;
            }
            snprintf(r->id, sizeof r->id, "%s/%s", src[i].name, text_of(a, "name"));
        }
    }
    /* Installed ones no list has: from git, or their source is gone. */
    int n = installed_list(names, 1000);
    for (int i = 0; i < n && nrows < 4000; i++) {
        int known = 0;
        for (int k = 0; k < nrows; k++)
            known |= rows[k].rec && !strcmp(text_of(rows[k].rec, "name"), names[i]);
        if (known)
            continue;
        cJSON *rec = installed_now(names[i]);
        if (!rec)
            continue;
        struct row *r = &rows[nrows++];
        r->at = -1;
        r->app = NULL;
        r->rec = rec;
        snprintf(r->id, sizeof r->id, "%s", names[i]);
    }
}

/* ---- The Apps page ------------------------------------------------------------ */

static int has(const char *s, const char *w)
{
    size_t n = strlen(w);
    for (; *s; s++)
        if (!strncasecmp(s, w, n))
            return 1;
    return !n;
}

static const char *state_of(const struct row *r)
{
    static char t[80];
    if (!r->rec)
        return "";
    if (flag_of(r->rec, "unfinished"))
        return _("not complete");
    if (r->app && os_fit(r->app) <= OS_MAYBE && version_cmp(text_of(r->app, "version"), text_of(r->rec, "version")) > 0) {
        snprintf(t, sizeof t, _("installed: %.30s"), text_of(r->rec, "version"));
        return t;
    }
    return strcmp(text_of(r->rec, "form"), "app") ? _("in /usr/local") : _("installed");
}

static struct row *current(void)
{
    int i = mgf_list_current(apps);
    return i < 0 ? NULL : mgf_list_data(apps, i);
}

static void show_about(void)
{
    static char t[6000];
    struct row *r = current();
    int n = 0;
    t[0] = '\0';
    if (r) {
        const cJSON *a = r->app ? r->app : r->rec;
        n = snprintf(t, sizeof t, "%.100s %.30s", *text_of(a, "title") ? text_of(a, "title") : r->id, text_of(a, "version"));
        if (*text_of(a, "company"))
            n += snprintf(t + n, sizeof t - (size_t)n, " - %.100s", text_of(a, "company"));
        n += snprintf(t + n, sizeof t - (size_t)n, "\n%.2000s", text_of(a, "description"));
        if (*text_of(a, "changes"))
            n += snprintf(t + n, sizeof t - (size_t)n, "\n%s %.2000s", _("New:"), text_of(a, "changes"));
        int fit = r->app ? os_fit(r->app) : OS_FITS;
        if (fit != OS_FITS) {
            n += snprintf(t + n, sizeof t - (size_t)n, "\n");
            n += snprintf(t + n, sizeof t - (size_t)n, fit == OS_TOO_OLD ? _("Needs LeptOS %.30s or newer") :
                          fit == OS_TOO_NEW ? _("Runs on LeptOS up to %.30s only") :
                          _("Made for LeptOS %.30s: it may not run on this one"),
                          text_of(r->app, fit == OS_TOO_NEW ? "last_os" : "needs_os"));
        }
        if (r->app)
            snprintf(t + n, sizeof t - (size_t)n, _("\nFrom %s, %.0f KB"), src[r->at].title, number_of(a, "size") / 1024 + 0.5);
        else
            snprintf(t + n, sizeof t - (size_t)n, _("\nFrom %.60s"), text_of(a, "source"));
    }
    mgf_set_text(about, t);
    int newer = r && r->app && r->rec && version_cmp(text_of(r->app, "version"), text_of(r->rec, "version")) > 0;
    int is_app = r && r->rec && !strcmp(text_of(r->rec, "form"), "app");
    int idle = !mgf_visible(stop_b), fits = r && r->app && os_fit(r->app) <= OS_MAYBE;
    mgf_set_text(install, newer && is_app ? _("&Update") : _("&Install as an app"));
    mgf_set_enabled(install, idle && fits && (!is_app || newer || flag_of(r->rec, "unfinished")));
    mgf_set_enabled(local, idle && fits && flag_of(r->app, "system") && (!r->rec || is_app || newer));
    mgf_set_enabled(remove_b, idle && r && r->rec);
    mgf_set_enabled(undo, idle && r && r->rec);
    mgf_set_enabled(details, idle && r && r->app);
}

static void fill_apps(void)
{
    char keep[80] = "", want[60];
    struct row *was = current();
    if (was)
        snprintf(keep, sizeof keep, "%s", was->id);
    int cat = mgf_combo_current(category);
    snprintf(want, sizeof want, "%s", cat > 1 ? mgf_text(category) : "");
    filling = 1;
    mgf_list_clear(apps);
    for (int i = 0; i < nrows; i++) {
        struct row *r = &rows[i];
        const cJSON *a = r->app ? r->app : r->rec;
        const char *q = mgf_text(search);
        if ((cat == 1 && !r->rec) || (cat <= 0 && !r->app) || (*want && strcmp(want, text_of(a, "category"))) ||
            !(has(text_of(a, "name"), q) || has(text_of(a, "title"), q) || has(text_of(a, "description"), q)))
            continue;
        int k = mgf_list_add(apps, *text_of(a, "title") ? text_of(a, "title") : text_of(a, "name"));
        mgf_list_set_cell(apps, k, 1, text_of(a, "version"));
        mgf_list_set_cell(apps, k, 2, state_of(r));
        mgf_list_set_cell(apps, k, 3, r->at < 0 ? text_of(a, "source") : src[r->at].name);
        mgf_list_set_data(apps, k, r);
        if (!strcmp(r->id, keep))
            mgf_list_set_current(apps, k);
    }
    if (mgf_list_current(apps) < 0 && mgf_list_count(apps))
        mgf_list_set_current(apps, 0);
    filling = 0;
    show_about();
}

static void fill_categories(void)
{
    char was[60];
    int at = mgf_combo_current(category);
    snprintf(was, sizeof was, "%s", at > 1 ? mgf_text(category) : "");
    filling = 1;
    mgf_combo_clear(category);
    mgf_combo_add(category, _("All"));
    mgf_combo_add(category, _("Installed"));
    static const char *names[60];
    int n = 0;
    for (int i = 0; i < nrows; i++) {
        const char *c = text_of(rows[i].app, "category");
        int known = !*c;
        for (int k = 0; k < n; k++)
            known |= !strcmp(names[k], c);
        if (!known && n < 60) {
            names[n++] = c;
            int k = mgf_combo_add(category, c);
            if (!strcmp(c, was))
                at = k;
        }
    }
    mgf_combo_set_current(category, at < 0 || at >= mgf_combo_count(category) ? 0 : at);
    filling = 0;
}

static void source_buttons(const struct source *s)
{
    mgf_set_enabled(src_remove, s != NULL);
    mgf_set_enabled(src_switch, s != NULL);
    mgf_set_enabled(src_key, s && !strcmp(s->type, "packs"));
    mgf_set_enabled(src_build, s && !strcmp(s->type, "git"));
}

static void fill_sources(void)
{
    char id[17], ids[60];
    filling = 1;
    mgf_list_clear(sources);
    for (int i = 0; i < nsrc; i++) {
        int k = mgf_list_add(sources, src[i].title);
        mgf_list_set_cell(sources, k, 1, src[i].on ? _("on") : _("off"));
        mgf_list_set_cell(sources, k, 2, !strcmp(src[i].type, "git") ? "git" : _("packs"));
        ids[0] = '\0';
        if (key_id(src[i].app_key, id))
            snprintf(ids, sizeof ids, "%s", id);
        if (key_id(src[i].system_key, id))
            strcat(strcat(ids, ", "), id);
        if (!strcmp(src[i].type, "git"))
            snprintf(ids, sizeof ids, "%s", *src[i].ssh_key ? "SSH" : _("none"));
        mgf_list_set_cell(sources, k, 3, ids);
        mgf_list_set_cell(sources, k, 4, src[i].url);
        mgf_list_set_data(sources, k, &src[i]);
    }
    filling = 0;
    struct source *s = mgf_list_current(sources) < 0 ? NULL : mgf_list_data(sources, mgf_list_current(sources));
    source_buttons(s);
}

/* ---- Running scpt --------------------------------------------------------------- */

static pid_t child;
static int from_child = -1, to_child = -1;
static char line[4000];
static size_t line_n;
static char said[8000];                 /* since the start or the last question: what it is about */
static int quiet, had_error;            /* quiet: "updates", whose lines fill the page */
static void (*after)(void);

static MgfWidget *page;                 /* the open app page, for its pictures */
static MgfWidget *page_icon, *page_shots;

static void set_busy(int on)
{
    mgf_set_visible(stop_b, on);
    mgf_set_visible(busy, on);
    mgf_set_enabled(refresh_b, !on);
    mgf_set_enabled(update_all, !on && mgf_list_count(updates) > 0);
    mgf_set_enabled(update_os, !on);
    show_about();
}

/* A question of scpt's, below what it is about: that can be long (30 commits,
   40 files), so it scrolls. */
static int ask(const char *about, const char *question)
{
    MgfWidget *d = mgf_dialog(win, _("Software Center"), 600, 380), *box = mgf_vbox(d);
    MgfWidget *t = mgf_textedit(box, about);
    mgf_textedit_set_readonly(t, 1);
    mgf_textedit_set_wrap(t, 1);
    mgf_set_stretch(t, 1);
    mgf_label_set_wrap(mgf_label(box, question), 2);
    mgf_dialog_buttons(d, box, MGF_OK | MGF_CANCEL);
    int yes = mgf_dialog_run(d) == 1;
    mgf_close(d);
    return yes;
}

static void take_line(char *s)
{
    char *v[6] = { "", "", "", "", "", "" };
    int n = 0;
    if (!strncmp(s, "@ask\t", 5)) {
        int yes = ask(said, s + 5);
        said[0] = '\0';
        if (write(to_child, yes ? "y\n" : "n\n", 2) != 2)
            log_text("?\n");
        return;
    }
    if (*s == '@' || quiet)
        for (char *p = s; p && n < 6; n++) {
            v[n] = p;
            if ((p = strchr(p, '\t')))
                *p++ = '\0';
        }
    if (!strcmp(v[0], "@progress")) {
        mgf_set_value(busy, atoi(v[2]));
    } else if (!strcmp(v[0], "@icon") && page) {
        mgf_image_set(page_icon, v[1]);
    } else if (!strcmp(v[0], "@picture") && page) {
        mgf_image(page_shots, v[1]);
    } else if (!strcmp(v[0], "@updated")) {
        char t[200];
        snprintf(t, sizeof t, *v[2] ? _("LeptOS is %s after a restart. Restart it from the desktop's menu.") :
                 _("LeptOS is %s now."), v[1]);
        mgf_message(win, "info", "ok", t);
    } else if (quiet && (!strcmp(v[0], "system") || !strcmp(v[0], "app") || !strcmp(v[0], "git"))) {
        int sys = v[0][0] == 's', k = mgf_list_add(updates, sys ? "LeptOS" : v[0][0] == 'g' ? v[1] : v[2]);
        mgf_list_set_cell(updates, k, 1, v[0][0] == 'g' ? v[2] : sys ? v[2] : v[3]);
        mgf_list_set_cell(updates, k, 2, v[0][0] == 'g' ? v[3] : sys ? v[3] : v[4]);
        mgf_list_set_cell(updates, k, 3, sys ? !strcmp(v[4], "security") ? _("SECURITY update") :
                          !strcmp(v[4], "fix") ? _("repairs") : _("new version") : v[0][0] == 'g' && *v[4] ? v[4] : "");
        mgf_list_set_cell(updates, k, 4, v[1]);
        mgf_list_set_data(updates, k, sys ? "s" : v[0][0] == 'g' ? "g" : "a");
    } else if (*s != '@') {
        size_t n = strlen(said);
        if (n + strlen(s) + 2 < sizeof said)
            sprintf(said + n, "%s\n", s);
        log_text(s);
        log_text("\n");
    }
}

static void poll_child(void *data)
{
    char buf[2048];
    ssize_t n;
    static int inside;                  /* a question's own loop runs timers too */
    (void)data;
    if (!child || inside)
        return;
    inside = 1;
    while ((n = read(from_child, buf, sizeof buf)) > 0)
        for (ssize_t i = 0; i < n; i++) {
            if (buf[i] != '\n' && line_n < sizeof line - 1) {
                line[line_n++] = buf[i];
                continue;
            }
            line[line_n] = '\0';
            line_n = 0;
            take_line(line);
        }
    int st;
    if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) {
        while (waitpid(child, &st, 0) < 0 && errno == EINTR)
            ;
        close(from_child);
        close(to_child);
        child = 0;
        had_error = st != 0;
        mgf_statusbar_message(bar, had_error ? _("Not done; the log says why.") : _("Ready."));
        set_busy(0);
        void (*next)(void) = after;
        after = NULL;
        if (next)
            next();
    }
    inside = 0;
}

/* Start scpt with these words (NULL at the end); then: what comes after. */
static void scpt(const char *what, void (*then)(void), const char *const *words)
{
    int in[2], out[2], n = 0, e;
    char *v[24];
    posix_spawn_file_actions_t fa;
    posix_spawnattr_t at;
    if (child)
        return;
    v[n++] = SCPT;
    v[n++] = "--plain";
    while (*words && n < 23)
        v[n++] = (char *)*words++;
    v[n] = NULL;
    if (pipe(in) != 0)
        return;
    if (pipe(out) != 0) {
        close(in[0]);
        close(in[1]);
        return;
    }
    for (int i = 0; i < 2; i++) {
        fcntl(in[i], F_SETFD, FD_CLOEXEC);
        fcntl(out[i], F_SETFD, FD_CLOEXEC);
    }
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, in[0], 0);
    posix_spawn_file_actions_adddup2(&fa, out[1], 1);
    posix_spawn_file_actions_adddup2(&fa, out[1], 2);
    /* A group of its own: Stop is for what scpt started, too (git, a build). */
    posix_spawnattr_init(&at);
    posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP);
    posix_spawnattr_setpgroup(&at, 0);
    e = posix_spawn(&child, SCPT, &fa, &at, v, environ);
    posix_spawnattr_destroy(&at);
    posix_spawn_file_actions_destroy(&fa);
    close(in[0]);
    close(out[1]);
    to_child = in[1];
    from_child = out[0];
    if (e) {
        child = 0;
        close(to_child);
        close(from_child);
        mgf_message(win, "error", "ok", strerror(e));
        return;
    }
    fcntl(from_child, F_SETFL, O_NONBLOCK);
    line_n = 0;
    said[0] = '\0';
    after = then;
    mgf_set_value(busy, 0);
    mgf_statusbar_message(bar, what);
    set_busy(1);
}
#define RUN_SCPT(what, then, ...) scpt(what, then, (const char *const[]){ __VA_ARGS__, NULL })

static void updates_done(void)
{
    quiet = 0;
    char t[80];
    int n = mgf_list_count(updates);
    snprintf(t, sizeof t, n ? ngettext("There is %d update.", "There are %d updates.", (unsigned long)n) :
             nsrc ? _("Everything is up to date.") : _("There are no sources yet: add one on the Sources page."), n);
    if (!had_error)                     /* said: a source that could not be read */
        mgf_statusbar_message(bar, *said ? _("Not done; the log says why.") : t);
    set_busy(0);
}

static void find_updates(void)
{
    mgf_list_clear(updates);
    quiet = 1;
    RUN_SCPT(_("Looking for updates..."), updates_done, "updates");
}

/* Everything anew, after something was done. */
static void reload(void)
{
    int failed = had_error;
    load();
    fill_categories();
    fill_apps();
    fill_sources();
    if (!failed)
        find_updates();
}

/* ---- What the buttons do ------------------------------------------------------------ */

static void on_install(MgfWidget *w, void *as)
{
    struct row *r = current();
    (void)w;
    if (r && r->app)
        RUN_SCPT(_("Installing..."), reload, "install", as, r->id);
}

static void on_remove(MgfWidget *w, void *what)
{
    struct row *r = current();
    char q[200];
    (void)w;
    if (!r || !r->rec)
        return;
    snprintf(q, sizeof q, strcmp(what, "undo") ? _("Remove %s?") : _("Go back to the version of %s from before?"),
             text_of(r->rec, "name"));
    if (mgf_message(win, "warning", "yesno", q) == 0)
        RUN_SCPT(_("Working..."), reload, what, text_of(r->rec, "name"));
}

static void on_refresh(MgfWidget *w, void *data)
{
    (void)w, (void)data;
    RUN_SCPT(_("Getting the lists..."), reload, "refresh");
}

static void stop_child(void)
{
    if (child)
        kill(-child, SIGTERM);          /* (root's part, once begun, finishes) */
}

static void on_stop(MgfWidget *w, void *data)
{
    (void)w, (void)data;
    stop_child();
}

static void on_page_closed(MgfWidget *w, void *data)
{
    (void)w, (void)data;
    page = page_icon = page_shots = NULL;
}

static void on_page_esc(MgfWidget *w, void *data)
{
    (void)w, (void)data;
    mgf_close(page);
}

static void on_details(MgfWidget *w, void *data)
{
    struct row *r = current();
    (void)w, (void)data;
    if (!r || !r->app || child)
        return;
    if (page)
        mgf_close(page);
    page = mgf_window(*text_of(r->app, "title") ? text_of(r->app, "title") : r->id, 620, 460, MGF_RESIZABLE);
    mgf_on(page, MGF_DESTROYED, on_page_closed, NULL);
    MgfWidget *area = mgf_scrollarea(page), *box = mgf_vbox(page);
    MgfWidget *head = mgf_hbox(box);
    page_icon = mgf_image(head, "");
    mgf_set_stretch(mgf_label(head, text_of(r->app, "title")), 1);
    MgfWidget *t = mgf_label(box, mgf_text(about));
    int lines = 1, n = 0;
    for (const char *c = mgf_text(about); *c; c++, n++)
        if (*c == '\n' || n == 75)
            lines++, n = 0;
    mgf_label_set_wrap(t, lines);
    mgf_shortcut(page, "Esc", on_page_esc, NULL);
    page_shots = mgf_vbox(box);
    mgf_scrollarea_set_widget(area, box);
    RUN_SCPT(_("Getting the pictures..."), NULL, "pictures", r->id);
}

static void on_update_all(MgfWidget *w, void *data)
{
    int i = mgf_list_current(updates);
    const char *kind = i < 0 ? "" : mgf_list_data(updates, i);
    (void)w, (void)data;
    /* A git source is built one at a time: the one that is chosen. */
    if (*kind == 'g')
        RUN_SCPT(_("Building..."), reload, "build", mgf_list_cell(updates, i, 0));
    else
        RUN_SCPT(_("Installing..."), reload, "upgrade");
}

static void on_update_os(MgfWidget *w, void *how)
{
    (void)w;
    if (how)
        RUN_SCPT(_("Updating LeptOS..."), reload, "system", how);
    else
        RUN_SCPT(_("Updating LeptOS..."), reload, "system");
}

static void on_git_log(MgfWidget *w, void *data)
{
    int i = mgf_list_current(updates);
    (void)w, (void)data;
    if (i >= 0 && *(const char *)mgf_list_data(updates, i) == 'g')
        RUN_SCPT(_("Reading..."), NULL, "log", mgf_list_cell(updates, i, 0));
}

static struct source *chosen(void)
{
    int i = mgf_list_current(sources);
    return i < 0 ? NULL : mgf_list_data(sources, i);
}

static void on_source(MgfWidget *w, void *what)
{
    struct source *s = chosen();
    char q[200];
    (void)w;
    if (!s)
        return;
    if (!strcmp(what, "switch"))
        what = s->on ? "off" : "on";
    snprintf(q, sizeof q, _("Remove the source %s? What came from it stays, without updates."), s->title);
    if (strcmp(what, "remove") || mgf_message(win, "warning", "yesno", q) == 0)
        RUN_SCPT(_("Working..."), reload, "source", what, s->name);
}

static void on_build(MgfWidget *w, void *data)
{
    struct source *s = chosen();
    (void)w, (void)data;
    if (s && !strcmp(s->type, "git"))
        RUN_SCPT(_("Building..."), reload, "build", s->name);
}

static void on_add(MgfWidget *w, void *data)
{
    (void)w, (void)data;
    MgfWidget *d = mgf_dialog(win, _("Add a source"), 560, 250), *box = mgf_vbox(d), *f = mgf_form(box);
    MgfWidget *url = mgf_lineedit(f, ""), *key = mgf_lineedit(f, ""), *sys = mgf_lineedit(f, "");
    mgf_lineedit_set_placeholder(url, "https://");
    mgf_lineedit_set_placeholder(sys, _("only if it offers updates of LeptOS"));
    mgf_form_row(f, _("&Address:"), url);
    mgf_form_row(f, _("&Key for apps:"), key);
    mgf_form_row(f, _("Key for the &system:"), sys);
    MgfWidget *t = mgf_label(box, _("Take the keys from a place you trust. Apps have all your rights: add only sources "
                                    "you trust."));
    mgf_label_set_wrap(t, 3);
    mgf_spacer(box);
    mgf_dialog_buttons(d, box, MGF_OK | MGF_CANCEL);
    mgf_set_focus(url);
    if (mgf_dialog_run(d) == 1) {
        if (*mgf_text(sys))
            RUN_SCPT(_("Adding..."), reload, "source", "add", mgf_text(url), mgf_text(key), mgf_text(sys));
        else
            RUN_SCPT(_("Adding..."), reload, "source", "add", mgf_text(url), mgf_text(key));
    }
    mgf_close(d);
}

static void on_add_git(MgfWidget *w, void *data)
{
    static const char *const how[] = { "--branch", "--tag", "--tags" };
    (void)w, (void)data;
    MgfWidget *d = mgf_dialog(win, _("Add a git source"), 560, 290), *box = mgf_vbox(d), *f = mgf_form(box);
    MgfWidget *name = mgf_lineedit(f, ""), *url = mgf_lineedit(f, ""), *kind = mgf_combobox(f);
    MgfWidget *ref = mgf_lineedit(f, "main"), *key = mgf_lineedit(f, "");
    mgf_combo_add(kind, _("a branch"));
    mgf_combo_add(kind, _("one tag"));
    mgf_combo_add(kind, _("the newest tag like (v*)"));
    mgf_combo_set_current(kind, 0);
    mgf_lineedit_set_placeholder(url, "https://");
    mgf_lineedit_set_placeholder(key, _("a file, if its commits or tags are signed"));
    mgf_form_row(f, _("&Name:"), name);
    mgf_form_row(f, _("&Address:"), url);
    mgf_form_row(f, _("&Follows:"), kind);
    mgf_form_row(f, "", ref);
    mgf_form_row(f, _("&SSH key:"), key);
    mgf_spacer(box);
    mgf_dialog_buttons(d, box, MGF_OK | MGF_CANCEL);
    mgf_set_focus(name);
    if (mgf_dialog_run(d) == 1) {
        const char *h = how[mgf_combo_current(kind) > 0 ? mgf_combo_current(kind) : 0];
        if (*mgf_text(key))
            RUN_SCPT(_("Adding..."), reload, "source", "add-git", mgf_text(name), mgf_text(url), h, mgf_text(ref), "--ssh-key",
                     mgf_text(key));
        else
            RUN_SCPT(_("Adding..."), reload, "source", "add-git", mgf_text(name), mgf_text(url), h, mgf_text(ref));
    }
    mgf_close(d);
}

/* When software-check looks for updates: check.c reads the file. */
static const char *const check_when[] = { "never", "daily", "monday" };
static const char *check_file(void)
{
    return path("%s/.config/software-check", getenv("HOME") ? getenv("HOME") : "");
}

static int check_now(void)
{
    char when[16] = "";
    FILE *f = fopen(check_file(), "r");
    if (f) {
        if (fgets(when, sizeof when, f))
            when[strcspn(when, "\n")] = '\0';
        fclose(f);
    }
    return !strcmp(when, "daily") ? 1 : !strcmp(when, "monday") ? 2 : 0;
}

static void on_check(MgfWidget *w, void *data)
{
    int i = mgf_combo_current(w);
    char text[16];
    (void)data;
    if (i < 0 || i > 2)
        return;
    make_dirs(path("%s/.config", getenv("HOME") ? getenv("HOME") : ""), 0700);
    snprintf(text, sizeof text, "%s\n", check_when[i]);
    write_file(check_file(), text, strlen(text), 0600);
}

static void on_filter(MgfWidget *w, void *data) { (void)w, (void)data; if (!filling) fill_apps(); }
static void on_row(MgfWidget *w, void *data) { (void)w, (void)data; if (!filling) show_about(); }
static void on_source_row(MgfWidget *w, void *data)
{
    struct source *s = filling ? NULL : chosen();
    (void)w, (void)data;
    if (filling)
        return;
    source_buttons(s);
}

static void on_close(MgfWidget *w, void *data)
{
    (void)data;
    if (child && mgf_message(win, "warning", "yesno", _("Something is still being done. Close anyway?")) != 0)
        mgf_cancel(w);
    else
        stop_child();
}

static void on_about(MgfMenuItem *i, void *data)
{
    (void)i, (void)data;
    mgf_message(win, "info", "ok", _("LeptOS Software Center\nApps and updates from sources you choose.\nThe same in a "
                                     "terminal: scpt"));
}
static void menu_refresh(MgfMenuItem *i, void *d) { (void)i, (void)d; on_refresh(NULL, NULL); }
static void menu_quit(MgfMenuItem *i, void *d) { (void)i, (void)d; mgf_emit(win, MGF_CLOSE) ? (void)0 : mgf_close(win); }

/* ---- The window --------------------------------------------------------------------------- */

static MgfWidget *button(MgfWidget *row, const char *text, MgfHandler fn, const void *data)
{
    MgfWidget *b = mgf_button(row, text);
    mgf_on(b, MGF_CLICKED, fn, (void *)data);
    return b;
}

static void build(void)
{
    win = mgf_window(_("Software Center"), 820, 600, MGF_RESIZABLE);
    MgfWidget *mb = mgf_menubar(win);
    MgfMenu *m = mgf_menu_new();
    mgf_menu_add(m, _("&Refresh"), "F5", menu_refresh, NULL);
    mgf_menu_add_separator(m);
    mgf_menu_add(m, _("&Quit"), "Ctrl+Q", menu_quit, NULL);
    mgf_menubar_add(mb, _("&File"), m);
    m = mgf_menu_new();
    mgf_menu_add(m, _("&About"), NULL, on_about, NULL);
    mgf_menubar_add(mb, _("&Help"), m);
    bar = mgf_statusbar(win);

    MgfWidget *all = mgf_vbox(win), *row, *p;
    tabs = mgf_tabs(all);
    mgf_set_stretch(tabs, 1);

    p = mgf_tabs_add(tabs, _("A&pps"));
    row = mgf_hbox(p);
    search = mgf_lineedit(row, "");
    mgf_lineedit_set_placeholder(search, _("Search..."));
    mgf_set_stretch(search, 1);
    category = mgf_combobox(row);
    mgf_set_size_hint(category, 180, -1);
    apps = mgf_listview(p);
    mgf_set_stretch(apps, 1);
    mgf_list_add_column(apps, _("App"), -1);
    mgf_list_add_column(apps, _("Version"), 100);
    mgf_list_add_column(apps, _("State"), 160);
    mgf_list_add_column(apps, _("Source"), 120);
    about = mgf_label(p, "");
    mgf_label_set_wrap(about, 5);
    row = mgf_hbox(p);
    install = button(row, _("&Install as an app"), on_install, "--app");
    local = button(row, _("Install into /usr/&local"), on_install, "--local");
    remove_b = button(row, _("Re&move"), on_remove, "remove");
    undo = button(row, _("&Version before"), on_remove, "undo");
    mgf_spacer(row);
    details = button(row, _("&Details"), on_details, NULL);

    p = mgf_tabs_add(tabs, _("&Updates"));
    updates = mgf_listview(p);
    mgf_set_stretch(updates, 1);
    mgf_list_add_column(updates, _("What"), -1);
    mgf_list_add_column(updates, _("Installed"), 110);
    mgf_list_add_column(updates, _("New"), 110);
    mgf_list_add_column(updates, _("Kind"), 180);
    mgf_list_add_column(updates, _("Source"), 120);
    row = mgf_hbox(p);
    update_all = button(row, _("&Install the apps' updates"), on_update_all, NULL);
    update_os = button(row, _("Update &LeptOS"), on_update_os, NULL);
    button(row, _("Only &patches"), on_update_os, "--patches");
    mgf_spacer(row);
    git_log = button(row, _("&What changed"), on_git_log, NULL);

    p = mgf_tabs_add(tabs, _("&Sources"));
    sources = mgf_listview(p);
    mgf_set_stretch(sources, 1);
    mgf_list_add_column(sources, _("Source"), 170);
    mgf_list_add_column(sources, "", 40);
    mgf_list_add_column(sources, _("Type"), 60);
    mgf_list_add_column(sources, _("Keys"), 170);
    mgf_list_add_column(sources, _("Address"), -1);
    row = mgf_hbox(p);
    button(row, _("&Add..."), on_add, NULL);
    button(row, _("Add &git..."), on_add_git, NULL);
    src_remove = button(row, _("Re&move"), on_source, "remove");
    src_switch = button(row, _("&On / off"), on_source, "switch");
    src_key = button(row, _("New &key"), on_source, "new-key");
    src_build = button(row, _("&Build"), on_build, NULL);
    row = mgf_hbox(p);
    mgf_label(row, _("Look for updates by itself:"));
    checking = mgf_combobox(row);
    mgf_combo_add(checking, _("Never"));
    mgf_combo_add(checking, _("Every day"));
    mgf_combo_add(checking, _("Every Monday"));
    mgf_combo_set_current(checking, check_now());
    mgf_label(row, _("It only tells you: nothing is installed by itself."));
    mgf_spacer(row);

    logview = mgf_textedit(all, "");
    mgf_textedit_set_readonly(logview, 1);
    mgf_set_size_hint(logview, -1, 90);
    row = mgf_hbox(all);
    refresh_b = button(row, _("&Refresh"), on_refresh, NULL);
    busy = mgf_progress(row, 100);
    mgf_set_stretch(busy, 1);
    stop_b = button(row, _("S&top"), on_stop, NULL);
    mgf_set_visible(busy, 0);
    mgf_set_visible(stop_b, 0);

    mgf_on(search, MGF_CHANGED, on_filter, NULL);
    mgf_on(category, MGF_CHANGED, on_filter, NULL);
    mgf_on(apps, MGF_CHANGED, on_row, NULL);
    mgf_on(apps, MGF_ACTIVATED, on_details, NULL);
    mgf_on(updates, MGF_ACTIVATED, on_git_log, NULL);
    mgf_on(sources, MGF_CHANGED, on_source_row, NULL);
    mgf_on(checking, MGF_CHANGED, on_check, NULL);
    mgf_on(win, MGF_CLOSE, on_close, NULL);
    mgf_set_focus(search);
}

int main(int argc, char **argv)
{
    setlocale(LC_ALL, "");
    bindtextdomain("software", "/apps/software/locale");
    textdomain("software");
    signal(SIGPIPE, SIG_IGN);
    set_environment();
    mgf_init(argc, argv);
    build();
    reload();
    if (argc > 1 && !strcmp(argv[1], "--updates"))
        mgf_tabs_set_current(tabs, 1);
    if (!nsrc)
        mgf_tabs_set_current(tabs, 2);
    mgf_timer(100, 1, poll_child, NULL);
    int r = mgf_run();
    return r;
}
