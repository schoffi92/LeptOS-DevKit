/*
 * software-root - the part of the Software Center that runs as root. It
 * checks and copies, no more: nothing that came from a source is run, not
 * even to look at it. scpt starts it through sudo:
 *
 *   software-root COMMAND ... TOKEN
 *
 * The password prompt shows the beginning of that, so each command first says
 * what it is about; and that is checked, as the rest is.
 *
 *   source-put NAME FILE         a source's .conf
 *   source-remove NAME
 *   source-key NAME app|system FILE
 *                                a new key: FILE is the notice, FILE.minisig
 *                                the old key's signature
 *   pack APP NAME INDEX PACK app|local
 *                                the app in PACK, from source NAME, as INDEX
 *                                (and INDEX.minisig) describes it
 *   tree NAME APP VERSION COMMIT REF FILE SHA256
 *                                files built from git source NAME, into
 *                                /usr/local (FILE: store.c's tree_pack)
 *   remove APP
 *   undo APP                     the version before
 *   update VERSION NAME INDEX PATCH
 *                                a system patch to VERSION from source NAME
 *
 *   install APP,APP... FILE      several packs: each a line of FILE, "pack" and its
 *                                words apart by tabs; in order, up to the first
 *                                that fails
 *
 * Every file named is the user's, who may change it at any moment. So each
 * is copied first to STATE/work, where only root writes, and checked there.
 * sudo does not tell how a program ended: STATE/result does, with the TOKEN;
 * and what it prints is lost without a terminal: it goes to STATE/log.
 */
#include "store.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

const char *program = "software-root";
static char work[400];

/* The user's file into work/, as `name`; its path there, or NULL. */
static const char *take(const char *file, const char *name, unsigned long long max)
{
    struct stat st;
    if (*file != '/') {
        say(file, "is no full path");
        return NULL;
    }
    if (stat(file, &st) != 0 || !S_ISREG(st.st_mode) || (unsigned long long)st.st_size > max) {
        say(file, "is not there, or not what it should be");
        return NULL;
    }
    /* (path()'s buffers are used again soon; these last for a command.) */
    static char kept[8][512];
    static int at;
    char *to = kept[at = (at + 1) % 8];
    snprintf(to, sizeof *kept, "%s/%s", work, name);
    return copy_file(file, to, 0600) ? NULL : to;
}

/* ---- The registry of what is installed ------------------------------------ */

static cJSON *new_record(const char *name, const char *source, const char *version, const char *form)
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "name", name);
    cJSON_AddStringToObject(r, "source", source);
    cJSON_AddStringToObject(r, "version", version);
    cJSON_AddStringToObject(r, "form", form);
    cJSON_AddNumberToObject(r, "installed", (double)time(NULL));
    return r;
}

static void add_items(cJSON *a, const struct items *l, const struct items *but)
{
    for (int i = 0; i < l->n; i++) {
        const struct item *it = &l->v[i];
        char mode[8];
        if (but && items_find(but, it->path))
            continue;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "path", it->path);
        if (it->link) {
            cJSON_AddStringToObject(o, "link", it->link);
        } else {
            snprintf(mode, sizeof mode, "%04o", it->mode);
            cJSON_AddStringToObject(o, "mode", mode);
            cJSON_AddStringToObject(o, "sha256", it->sha);
        }
        cJSON_AddItemToArray(a, o);
    }
}

static int save(const char *file, const cJSON *r)
{
    char *t = must(cJSON_Print(r));
    int bad = write_file(file, t, strlen(t), 0644);
    free(t);
    return bad;
}

static const char *record_path(const char *name) { return sys_path(STATE "/installed/%s.json", name); }

/* ---- Files in PREFIX ------------------------------------------------------ */

/* The folders above PREFIX/p have to be real ones: a link among them could
   lead anywhere. `old`: links we made ourselves may go. */
static int way_ok(const char *p, const struct items *old)
{
    char part[300];
    struct stat st;
    snprintf(part, sizeof part, "%s", p);
    for (char *s = part; (s = strchr(s, '/')); *s++ = '/') {
        *s = '\0';
        const char *at = sys_path(PREFIX "/%s", part);
        if (lstat(at, &st) != 0)
            return 0;                   /* not there yet: nothing below either */
        if (S_ISDIR(st.st_mode))
            continue;
        const struct item *o = items_find(old, part);
        if (S_ISLNK(st.st_mode) && o && o->link)
            continue;                   /* put_all takes it away first */
        return say(at, "is no folder: nothing was installed");
    }
    return 0;
}

static int is_config(const char *p) { return !strncmp(p, "etc/", 4); }

/* Changed by somebody since we put it there? */
static int changed(const struct item *o)
{
    char now[65];
    return !o->link && !hash_file(sys_path(PREFIX "/%s", o->path), now) && strcmp(now, o->sha);
}

/* Is there a settings file in the place of n that is not ours to replace? */
static int users_own(const struct item *n, const struct item *o)
{
    return is_config(n->path) && !n->link && changed(n) && (!o || changed(o));
}

static void take_out(const struct item *o)
{
    char p[512];
    snprintf(p, sizeof p, "%s", sys_path(PREFIX "/%s", o->path));
    if (is_config(o->path))
        unlink(path("%s.new", p));
    if (is_config(o->path) && changed(o)) {
        say(p, "was changed, and stays");
        return;
    }
    if (unlink(p) != 0 && errno != ENOENT && errno != ENOTDIR) {
        say(p, "%s", strerror(errno));
        return;
    }
    size_t top = strlen(sys_path(PREFIX));
    for (char *s; (s = strrchr(p, '/')) && s > p + top;) {
        *s = '\0';
        if (rmdir(p) != 0)
            break;
    }
}

static void keep_done(const char *name);

/* The files of `new`, below `stage`, in place of those of `old`. rec: the
   new record, without "files" yet. */
static int put_all(const char *stage, const struct items *new, const struct items *old, cJSON *rec)
{
    const char *name = text_of(rec, "name");
    struct stat st;
    int bad = 0;
    for (int i = 0; i < new->n; i++) {
        const struct item *n = &new->v[i];
        if (way_ok(n->path, old))
            return 1;
        const char *p = sys_path(PREFIX "/%s", n->path);
        if (lstat(p, &st) != 0)
            continue;
        if (is_config(n->path) && !n->link && S_ISREG(st.st_mode))
            continue;                   /* settings from before, which stay */
        if (!items_find(old, n->path))
            return say(p, "is there already, and is not this app's: nothing was installed");
        if (S_ISDIR(st.st_mode))
            return say(p, "is a folder now: nothing was installed");
    }
    /* Until it is done, the record names the files of both: cut off, they
       can all still be removed, or put in again. */
    cJSON *all = cJSON_AddArrayToObject(rec, "files");
    cJSON_AddTrueToObject(rec, "unfinished");
    add_items(all, new, NULL);
    add_items(all, old, new);
    if (save(record_path(name), rec))
        return 1;
    keep_done(name);
    /* Links that are in the way of a folder. */
    for (int i = 0; i < old->n; i++)
        for (int k = 0; old->v[i].link && k < new->n; k++) {
            size_t l = strlen(old->v[i].path);
            if (!strncmp(new->v[k].path, old->v[i].path, l) && new->v[k].path[l] == '/') {
                unlink(sys_path(PREFIX "/%s", old->v[i].path));
                break;
            }
        }
    for (int i = 0; !bad && i < new->n; i++) {
        const struct item *n = &new->v[i], *o = items_find(old, n->path);
        char to[520], at[512];
        snprintf(at, sizeof at, "%s", sys_path(PREFIX "/%s", n->path));
        snprintf(to, sizeof to, "%s%s", at, users_own(n, o) ? ".new" : "");
        if (strcmp(to, at))
            say(at, "was changed, and stays: the new one is beside it (.new)");
        *strrchr(at, '/') = '\0';
        if (!real_way(sys_path(PREFIX), n->path)) {
            bad = say(at, "is no folder");
            break;
        }
        if ((bad = make_dirs(at, 0755)))
            break;
        if (n->link) {
            char tmp[540];
            snprintf(tmp, sizeof tmp, "%s.new-file", to);
            unlink(tmp);
            if (symlink(n->link, tmp) != 0 || rename(tmp, to) != 0)
                bad = say(to, "%s", strerror(errno));
        } else {
            bad = copy_file(path("%s/%s", stage, n->path), to, n->mode);
        }
    }
    if (bad)
        return say(name, "is not completely installed: install it again, or remove it");
    for (int i = 0; i < old->n; i++)
        if (!items_find(new, old->v[i].path))
            take_out(&old->v[i]);
    cJSON_DeleteItemFromObjectCaseSensitive(rec, "files");
    cJSON_DeleteItemFromObjectCaseSensitive(rec, "unfinished");
    add_items(cJSON_AddArrayToObject(rec, "files"), new, NULL);
    return save(record_path(name), rec);
}

/* ---- One step back --------------------------------------------------------- */

static int kept;                        /* keep() was called; keep_done() not yet */

static void drop_previous(const char *name)
{
    unlink(sys_path(STATE "/previous/%s.json", name));
    unlink(sys_path(STATE "/previous/%s.lapp", name));
    remove_tree(sys_path(STATE "/previous/%s", name));
}

/* Keep what is installed now, before something else replaces it: in work/
   first. Should the new one not be installed, previous/ is as it was. */
static int keep(const cJSON *rec)
{
    const char *name = text_of(rec, "name");
    char dir[512];
    int bad = 0;
    if (!rec || flag_of(rec, "unfinished"))
        return 0;
    snprintf(dir, sizeof dir, "%s/before", work);
    kept = 1;
    if (!strcmp(text_of(rec, "form"), "app")) {
        const char *p = pack_file(name);
        if (!p)
            return 0;
        bad = copy_file(p, path("%s.lapp", dir), 0600);
    } else {
        struct items l;
        items_of(rec, &l);
        for (int i = 0; !bad && i < l.n; i++) {
            char to[512];
            snprintf(to, sizeof to, "%s", path("%s/%s", dir, l.v[i].path));
            if (l.v[i].link)
                continue;
            *strrchr(to, '/') = '\0';
            bad = make_dirs(to, 0700);
            to[strlen(to)] = '/';
            /* One that somebody took away: then there is no way back to it. */
            if (!bad && copy_file(sys_path(PREFIX "/%s", l.v[i].path), to, 0600)) {
                items_free(&l);
                return remove_tree(dir);
            }
        }
        items_free(&l);
    }
    return bad ? say(name, "the version before cannot be kept") : save(path("%s.json", dir), rec);
}

/* It is being replaced now: what keep() kept is the version before. */
static void keep_done(const char *name)
{
    static const char *const part[] = { "", ".lapp", ".json" };     /* .json last: it says that the rest is there */
    if (!kept)
        return;
    kept = 0;
    drop_previous(name);
    if (access(path("%s/before.json", work), F_OK) != 0)
        return;
    for (int i = 0; i < 3; i++)
        if (rename(path("%s/before%s", work, part[i]), sys_path(STATE "/previous/%s%s", name, part[i])) != 0 &&
            errno != ENOENT) {
            say(name, "the version before cannot be kept: %s", strerror(errno));
            return;
        }
}

static int take_out_all(const cJSON *rec)
{
    struct items l;
    items_of(rec, &l);
    for (int i = 0; i < l.n; i++)
        take_out(&l.v[i]);
    items_free(&l);
    return 0;
}

/* ---- Packs ------------------------------------------------------------------ */

/* Is this library in the file? As a program names it, between two zeros. */
static int file_names(const char *file, const char *so)
{
    char want[300];
    int found = 0;
    size_t n = strlen(so) + 2, have = 0;
    FILE *f = fopen(file, "rb");
    if (!f)
        return 0;
    snprintf(want, sizeof want, "%c%s", 0, so);
    memcpy(want + 1, so, n - 1);
    char *buf = must(malloc(65536 + n));
    for (size_t k; !found && (k = fread(buf + have, 1, 65536, f)) > 0;) {
        have += k;
        for (char *p = buf, *end = buf + have; !found && (p = memchr(p, 0, (size_t)(end - p))); p++) {
            if ((size_t)(end - p) < n)
                break;
            found = !memcmp(p, want, n);
        }
        size_t rest = have < n ? have : n - 1;
        memmove(buf, buf + have - rest, rest);
        have = rest;
    }
    free(buf);
    fclose(f);
    return found;
}

/* The libraries a pack puts into /lib, by their sonames. */
static void libraries_of(const char *pack, struct items *l)
{
    char *t = zip_entry(pack, "manifest.json", 1 << 20, NULL);
    cJSON *m = t ? cJSON_Parse(t) : NULL;
    const cJSON *f;
    free(t);
    if (!strcmp(text_of(m, "type"), "library"))
        cJSON_ArrayForEach(f, cJSON_GetObjectItemCaseSensitive(m, "files")) {
            char name[256];
            if (strncmp(text_of(f, "path"), "lib/", 4))
                continue;
            snprintf(name, sizeof name, "%s", text_of(f, "path") + 4);
            cut_to_soname(name);
            if (!items_find(l, name))
                items_add(l, name);
        }
    cJSON_Delete(m);
}

/* pkg sees only whether packs need a library. Is there something in PREFIX
   that does, when the pack `name` goes, or `instead` comes in its place? */
static int still_needed(const char *name, const char *instead)
{
    static char names[1000][32];
    struct items l = { 0 }, stay = { 0 };
    int needed = 0, n = installed_list(names, 1000);
    const char *p = pack_file(name);
    if (p)
        libraries_of(p, &l);
    if (instead)
        libraries_of(instead, &stay);
    for (int i = 0; l.n && i < n; i++) {
        cJSON *r = strcmp(names[i], name) ? installed_read(names[i]) : NULL;
        struct items files = { 0 };
        if (r && strcmp(text_of(r, "form"), "app"))
            items_of(r, &files);
        for (int k = 0; k < l.n; k++)
            for (int j = 0; !items_find(&stay, l.v[k].path) && j < files.n; j++)
                if (!files.v[j].link && file_names(sys_path(PREFIX "/%s", files.v[j].path), l.v[k].path)) {
                    needed = say(name, "%s in " PREFIX " needs its %s: %s", names[i], l.v[k].path,
                                 instead ? "this version does not have it" : "remove that first");
                    break;
                }
        items_free(&files);
        cJSON_Delete(r);
    }
    items_free(&l);
    items_free(&stay);
    return needed;
}

static int pkg_install(const char *pack, const char *key, const char *name, const char *version)
{
    char kf[512], have[32], text[200];
    if (still_needed(name, pack))
        return 1;
    snprintf(kf, sizeof kf, "%s/key.pub", work);
    snprintf(text, sizeof text, "untrusted comment: a source's app key\n%.64s\n", key);
    if (write_file(kf, text, strlen(text), 0600))
        return 1;
    int r = RUN(NULL, -1, "pkg", "install", "--key", kf, (char *)pack);
    if (r != 0)
        return say(name, "pkg did not install it");
    if (!pack_version(name, have, sizeof have) || strcmp(have, version))
        return say(name, "pkg did not install this version");
    return 0;
}

/* The record's app is pkg's. "app_too": files in PREFIX, and the app as well,
   because a change from one to the other was cut off. */
static int has_app(const cJSON *rec) { return !strcmp(text_of(rec, "form"), "app") || flag_of(rec, "app_too"); }
static int has_files(const cJSON *rec) { return strcmp(text_of(rec, "form"), "app") != 0; }

static int app_too(cJSON *rec, int on)
{
    cJSON_DeleteItemFromObjectCaseSensitive(rec, "app_too");
    if (on)
        cJSON_AddTrueToObject(rec, "app_too");
    return save(record_path(text_of(rec, "name")), rec);
}

/* The app away, when its files are in PREFIX. */
static int drop_app(cJSON *rec)
{
    char have[32];
    const char *name = text_of(rec, "name");
    if (pack_version(name, have, sizeof have) &&
        (RUN(NULL, -1, "pkg", "remove", (char *)name) != 0 || pack_version(name, have, sizeof have)))
        return say(name, "is in " PREFIX " now, but the app was not removed: try again");
    return app_too(rec, 0);
}

/* The app in place of what rec (or NULL) says; r: its new record. */
static int put_app(const char *pack, const char *key, cJSON *rec, cJSON *r)
{
    const char *name = text_of(r, "name");
    int files = rec && has_files(rec), too = flag_of(rec, "app_too");
    /* Said before it is so: cut off after pkg, it is still known as ours. */
    if (files && !too && app_too(rec, 1))
        return 1;
    if (!rec) {
        cJSON_AddTrueToObject(r, "unfinished");
        if (save(record_path(name), r))
            return 1;
        cJSON_DeleteItemFromObjectCaseSensitive(r, "unfinished");
    }
    if (pkg_install(pack, key, name, text_of(r, "version"))) {
        if (files && !too)
            app_too(rec, 0);
        if (!rec)
            unlink(record_path(name));
        return 1;
    }
    keep_done(name);
    if (save(record_path(name), r))
        return 1;
    if (files)
        take_out_all(rec);
    return 0;
}

/* May source `s` have the app by this name? */
static int name_free(const char *name, const char *source, cJSON **rec)
{
    char have[32];
    *rec = installed_read(name);
    if (removed_since(*rec) && !flag_of(*rec, "unfinished")) {
        cJSON_Delete(*rec);             /* away with pkg: as if it had never been here */
        *rec = NULL;
        drop_previous(name);
    }
    if (*rec && strcmp(text_of(*rec, "source"), source))
        return !say(name, "is installed from %s, and is updated from there only (remove it first to take this one)",
                    text_of(*rec, "source"));
    int from_us = *rec && has_app(*rec);
    if (!from_us && pack_version(name, have, sizeof have))
        return !say(name, "is installed already, but not by the Software Center (sudo pkg remove %s first)", name);
    return 1;
}

/* The index of source s, into work/; also the serial, which never goes back. */
static cJSON *take_index(const struct source *s, const char *file)
{
    char text[40], *was;
    const char *p = take(file, "index.json", INDEX_MAX);
    if (!p || !take(path("%s.minisig", file), "index.json.minisig", 4096))
        return NULL;
    cJSON *x = index_load(s, p, NULL, NULL, 0);
    if (!x)
        return NULL;
    const char *sp = sys_path(STATE "/serial/%s", s->name);
    was = read_file(sp, 100, NULL);
    int old = was && number_of(x, "serial") < strtod(was, NULL);
    snprintf(text, sizeof text, "%.0f\n", number_of(x, "serial"));
    int same = was && !strcmp(was, text);
    free(was);
    if (old)
        say(s->name, "its list is older than the one used last: refresh it");
    if (old || (!same && write_file(sp, text, strlen(text), 0644))) {
        cJSON_Delete(x);
        return NULL;
    }
    return x;
}

/* The file an entry of the index describes, into work/. */
static const char *take_listed(const cJSON *entry, const char *file, const char *as)
{
    char hex[65];
    struct stat st;
    const char *p = take(file, as, 1ull << 31);
    if (!p)
        return NULL;
    if (stat(p, &st) != 0 || (double)st.st_size != number_of(entry, "size") || hash_file(p, hex) ||
        strcmp(hex, text_of(entry, "sha256"))) {
        say(file, "is not the file in the source's list");
        return NULL;
    }
    return p;
}

/* A pack's files out of it, into work/stage. */
static int unpack(const char *pack, const char *stage, struct items *l)
{
    char *t = zip_entry(pack, "manifest.json", 1 << 20, NULL);
    cJSON *m = t ? cJSON_Parse(t) : NULL;
    const cJSON *f;
    int bad = !m;
    free(t);
    memset(l, 0, sizeof *l);
    if (!flag_of(m, "system") || strcmp(text_of(m, "type"), "native-app"))
        bad = say(pack, "is not made for " PREFIX);
    cJSON_ArrayForEach(f, cJSON_GetObjectItemCaseSensitive(m, "files")) {
        const char *p = text_of(f, "path");
        char to[512];
        size_t n;
        if (bad)
            break;
        if (!prefix_path(p) || items_find(l, p)) {
            bad = say(p, "is no file an app may put in " PREFIX);
            break;
        }
        char *d = zip_entry(pack, p, 1u << 30, &n);
        snprintf(to, sizeof to, "%s", path("%s/%s", stage, p));
        *strrchr(to, '/') = '\0';
        bad = !d || make_dirs(to, 0700);
        to[strlen(to)] = '/';
        bad = bad || write_file(to, d, n, 0600);
        free(d);
        if (bad) {
            say(p, "cannot be unpacked");
            break;
        }
        struct item *i = items_add(l, p);
        i->mode = strtoul(text_of(f, "mode"), NULL, 8) & 0111 ? 0755 : 0644;
        bad = hash_file(to, i->sha) != 0;
    }
    cJSON_Delete(m);
    return bad || !l->n;
}

static int do_pack(const char *app_name, const char *source, const char *index, const char *file, const char *form)
{
    struct source s;
    struct items new = { 0 }, old = { 0 };
    cJSON *x = NULL, *rec = NULL, *r = NULL;
    const cJSON *a;
    char name[32] = "", stage[512], *t = NULL;
    int bad = 1, app = !strcmp(form, "app");
    if (source_read(source, &s) || strcmp(s.type, "packs") || !s.on) {
        return say(source, "is no source of packs, or is switched off");
    }
    if (!(x = take_index(&s, index)))
        return 1;
    /* Which app it is, the pack says itself; the index has to agree. */
    t = zip_entry(file, "manifest.json", 1 << 20, NULL);
    cJSON *m = t ? cJSON_Parse(t) : NULL;
    free(t);
    snprintf(name, sizeof name, "%s", text_of(m, "name"));
    cJSON_Delete(m);
    if (!plain_name(name) || !(a = index_app(x, name))) {
        say(file, "is no app of %s", source);
        goto out;
    }
    if (strcmp(name, app_name)) {
        say(file, "is %s, not %s", name, app_name);
        goto out;
    }
    const char *pack = take_listed(a, file, "pack.lapp"), *version = text_of(a, "version");
    if (!pack || !name_free(name, source, &rec))
        goto out;
    if (rec && version_cmp(version, text_of(rec, "version")) < 0) {
        say(name, "version %s is older than the installed %s (scpt undo goes back)", version, text_of(rec, "version"));
        goto out;
    }
    r = new_record(name, source, version, form);
    cJSON_AddStringToObject(r, "key", s.app_key);
    cJSON_AddStringToObject(r, "sha256", text_of(a, "sha256"));
    cJSON_AddStringToObject(r, "title", text_of(a, "title"));
    /* The same version again (a repair, or the other form) is no step back. */
    if (rec && strcmp(version, text_of(rec, "version")) && keep(rec))
        goto out;
    if (app) {
        bad = put_app(pack, s.app_key, rec, r);
    } else {
        int too = rec && has_app(rec);
        snprintf(stage, sizeof stage, "%s/stage", work);
        if (rec && has_files(rec))
            items_of(rec, &old);
        if (make_dirs(stage, 0700) || unpack(pack, stage, &new))
            goto out;
        if (too)                        /* until it is removed, below */
            cJSON_AddTrueToObject(r, "app_too");
        bad = put_all(stage, &new, &old, r) || (too && drop_app(r));
    }
    if (!bad)
        printf("%s %s: installed %s\n", name, version, app ? "as an app" : "into " PREFIX);
out:
    items_free(&new);
    items_free(&old);
    cJSON_Delete(x);
    cJSON_Delete(rec);
    cJSON_Delete(r);
    return bad;
}

/* ---- Files built from git ---------------------------------------------------- */

static int hex_ok(const char *s, size_t n) { return strlen(s) == n && strspn(s, "0123456789abcdef") == n; }

static int do_tree(char **v)
{
    const char *source = v[0], *name = v[1], *version = v[2], *commit = v[3], *ref = v[4], *file = v[5], *sha = v[6];
    struct source s;
    struct items new = { 0 }, old = { 0 };
    char hex[65], stage[512];
    cJSON *rec = NULL, *r = NULL;
    if (source_read(source, &s) || strcmp(s.type, "git") || !s.on)
        return say(source, "is no git source, or is switched off");
    if (!plain_name(name) || strlen(name) > 30 || !plain_name(version) || !hex_ok(commit, 40) || strlen(ref) > 100)
        return say(name, "this is not how a build is installed");
    const char *p = take(file, "tree", 1ull << 32);
    if (!p || hash_file(p, hex) || strcmp(hex, sha))
        return say(name, "the built files changed since you were asked");
    snprintf(stage, sizeof stage, "%s/stage", work);
    int bad = !name_free(name, source, &rec) || make_dirs(stage, 0700) || tree_unpack(p, stage, &new);
    if (!bad && rec) {
        items_of(rec, &old);
        if (strcmp(commit, text_of(rec, "commit")))
            bad = keep(rec);
    }
    if (!bad) {
        r = new_record(name, source, version, "local");
        cJSON_AddStringToObject(r, "commit", commit);
        cJSON_AddStringToObject(r, "ref", ref);
        cJSON_AddStringToObject(r, "title", s.title);
        bad = put_all(stage, &new, &old, r);
    }
    if (!bad)
        printf("%s %s: installed into " PREFIX ", %d files\n", name, version, new.n);
    items_free(&new);
    items_free(&old);
    cJSON_Delete(rec);
    cJSON_Delete(r);
    return bad;
}

/* ---- Away, and back ------------------------------------------------------------ */

static int do_remove(const char *name)
{
    cJSON *rec = installed_read(name);
    char have[32];
    int bad = 0;
    if (!rec)
        return say(name, "is not installed by the Software Center");
    if (still_needed(name, NULL))
        bad = 1;
    else if (has_app(rec) && pack_version(name, have, sizeof have) &&
        (RUN(NULL, -1, "pkg", "remove", (char *)name) != 0 || pack_version(name, have, sizeof have)))
        bad = say(name, "pkg did not remove it");
    if (!bad && has_files(rec))
        take_out_all(rec);
    if (!bad) {
        drop_previous(name);
        if (unlink(record_path(name)) != 0 && errno != ENOENT)      /* (it came with LeptOS) */
            bad = say(record_path(name), "%s", strerror(errno));
        else
            printf("%s: removed\n", name);
    }
    cJSON_Delete(rec);
    return bad;
}

static int do_undo(const char *name)
{
    char dir[512], stage[512], pack[520];
    struct items new = { 0 }, old = { 0 };
    int bad = 0;
    if (!plain_name(name))
        return 1;
    cJSON *now = installed_read(name);
    snprintf(dir, sizeof dir, "%s", sys_path(STATE "/previous/%s", name));
    char *t = read_file(path("%s.json", dir), 1 << 24, NULL);
    cJSON *was = t ? cJSON_Parse(t) : NULL;
    free(t);
    if (!now || !was) {
        bad = say(name, "there is no version before to go back to");
        goto out;
    }
    const char *version = text_of(was, "version");
    cJSON_DeleteItemFromObjectCaseSensitive(was, "app_too");
    if (!strcmp(text_of(was, "form"), "app")) {
        snprintf(pack, sizeof pack, "%s.lapp", dir);
        bad = put_app(pack, text_of(was, "key"), now, was);
    } else {
        int too = has_app(now);
        if (has_files(now))
            items_of(now, &old);
        /* Copied, not used where it is: put_all may be cut off. */
        items_of(was, &new);
        snprintf(stage, sizeof stage, "%s", dir);
        cJSON_DeleteItemFromObjectCaseSensitive(was, "files");
        if (too)
            cJSON_AddTrueToObject(was, "app_too");
        bad = put_all(stage, &new, &old, was) || (too && drop_app(was));
    }
    if (!bad) {
        printf("%s: back to %s\n", name, version);
        drop_previous(name);
    }
out:
    items_free(&new);
    items_free(&old);
    cJSON_Delete(now);
    cJSON_Delete(was);
    return bad;
}

/* ---- Sources ---------------------------------------------------------------------- */

static int put_source(const struct source *s)
{
    char *t = source_text(s);
    int bad = make_dirs(sys_path(SOURCES), 0755) || write_file(sys_path(SOURCES "/%s.conf", s->name), t, strlen(t), 0644);
    free(t);
    return bad;
}

static int do_source_put(const char *name, const char *file)
{
    struct source s, old;
    char why[200], *t;
    const char *p = take(file, "source.conf", 4096);
    if (!p || !(t = read_file(p, 4096, NULL)))
        return 1;
    int bad = source_parse(t, &s, why, sizeof why);
    free(t);
    if (bad)
        return say(file, "%s", why);
    if (strcmp(s.name, name))
        return say(file, "is source %s, not %s", s.name, name);
    /* A source that is there keeps its keys and address: only on and off,
       the title and what a git source follows may change here. */
    if (access(sys_path(SOURCES "/%s.conf", s.name), F_OK) == 0 &&
        (source_read(s.name, &old) || strcmp(old.url, s.url) || strcmp(old.type, s.type) ||
         strcmp(old.app_key, s.app_key) || strcmp(old.system_key, s.system_key) || strcmp(old.ssh_key, s.ssh_key)))
        return say(s.name, "is a source already, with another address or key (remove it first)");
    if (put_source(&s))
        return 1;
    printf("source %s: %s\n", s.name, s.on ? "on" : "off");
    return 0;
}

static int do_source_remove(const char *name)
{
    if (!plain_name(name))
        return 1;
    if (unlink(sys_path(SOURCES "/%s.conf", name)) != 0)
        return say(name, "%s", strerror(errno));
    unlink(sys_path(STATE "/serial/%s", name));
    printf("source %s: removed; what came from it stays, without updates\n", name);
    return 0;
}

static int do_source_key(const char *name, const char *which, const char *file)
{
    struct source s;
    char comment[200], want[200], line[300], *t;
    int system = !strcmp(which, "system");
    if (source_read(name, &s) || strcmp(s.type, "packs") || (!system && strcmp(which, "app")))
        return 1;
    char *key = system ? s.system_key : s.app_key;
    const char *p = take(file, "key.new", 1024);
    if (!p || !take(path("%s.minisig", file), "key.new.minisig", 4096))
        return 1;
    snprintf(want, sizeof want, "leptos-key %s %s", which, name);
    if (!*key || !signed_by(p, NULL, key, comment, sizeof comment) || strcmp(comment, want))
        return say(name, "the new key is not signed with the old one");
    t = read_file(p, 1024, NULL);
    snprintf(line, sizeof line, "%s ", want);
    char id[17];
    size_t l = strlen(line);
    int ok = t && !strncmp(t, line, l) && strlen(t) >= l + 56;
    if (ok) {
        t[l + 56] = '\0';
        ok = key_id(t + l, id);
        snprintf(key, 64, "%s", ok ? t + l : "");
    }
    free(t);
    if (!ok || !strcmp(s.app_key, s.system_key))
        return say(name, "the notice has no valid new key");
    if (put_source(&s))
        return 1;
    printf("source %s: its %s key is %s now\n", name, which, id);
    return 0;
}

/* ---- The system ----------------------------------------------------------------------- */

static int do_update(const char *to, const char *source, const char *index, const char *file)
{
    struct source s;
    char os[32], hex[65], kf[512], text[200];
    const cJSON *u, *found = NULL;
    if (source_read(source, &s) || strcmp(s.type, "packs") || !s.on || !*s.system_key)
        return say(source, "is no source of system updates");
    cJSON *x = take_index(&s, index);
    const char *p = x ? take(file, "update.lpatch", 1ull << 32) : NULL;
    int bad = !p || hash_file(p, hex) != 0;
    os_version(os, sizeof os);
    cJSON_ArrayForEach(u, cJSON_GetObjectItemCaseSensitive(x, "updates"))
        if (!bad && !strcmp(text_of(u, "sha256"), hex))
            found = u;
    if (!bad && !found)
        bad = say(file, "is not in the source's list");
    if (!bad && strcmp(text_of(found, "to"), to))
        bad = say(file, "goes to LeptOS %s, not %s", text_of(found, "to"), to);
    if (!bad && strcmp(text_of(found, "from"), os))
        bad = say(file, "is for LeptOS %s; this is %s", text_of(found, "from"), os);
    if (!bad) {
        snprintf(kf, sizeof kf, "%s/key.pub", work);
        snprintf(text, sizeof text, "untrusted comment: a source's system key\n%s\n", s.system_key);
        bad = write_file(kf, text, strlen(text), 0600);
    }
    if (!bad && RUN(NULL, -1, "lpatch", "apply", (char *)p, "--key", kf) != 0)
        bad = say(file, "lpatch did not apply it");
    if (!bad) {
        os_version(os, sizeof os);
        if (strcmp(os, text_of(found, "to")))
            bad = say(file, "the system is %s after it, not %s", os, text_of(found, "to"));
    }
    cJSON_Delete(x);
    return bad;
}

/* ---------------------------------------------------------------------------- */

static int command(int n, char **v)
{
#define IS(name, args) (!strcmp(v[0], name) && n == args + 1)
    if (!n)
        return 1;
    kept = 0;
    if (remove_tree(work) || make_dirs(work, 0700))
        return 1;
    if (IS("source-put", 2))    return do_source_put(v[1], v[2]);
    if (IS("source-remove", 1)) return do_source_remove(v[1]);
    if (IS("source-key", 3))    return do_source_key(v[1], v[2], v[3]);
    if (IS("pack", 5) && (!strcmp(v[5], "app") || !strcmp(v[5], "local")))
        return do_pack(v[1], v[2], v[3], v[4], v[5]);
    if (IS("tree", 7))          return do_tree(v + 1);
    if (IS("remove", 1))        return do_remove(v[1]);
    if (IS("undo", 1))          return do_undo(v[1]);
    if (IS("update", 4))        return do_update(v[1], v[2], v[3], v[4]);
    return say(v[0], "unknown command, or not with these words");
}

/* Several packs, by the lines of a file; `label` is what the user was told. */
static int do_install(const char *label, const char *file)
{
    enum { MOST = 200 };
    static char *lines[MOST][6];
    const char *names[MOST];
    char said[400], *t = read_file(file, 1 << 20, NULL), *next;
    int n = 0, bad = !t && say(file, "%s", strerror(errno));
    for (char *l = t; !bad && *l; l = next) {
        int k = 0;
        next = l + strcspn(l, "\n");
        if (*next)
            *next++ = '\0';
        for (char *w = strtok(l, "\t"); w && n < MOST && k < 7; w = strtok(NULL, "\t"), k++)
            if (k < 6)
                lines[n][k] = w;
        if (k != 6 || strcmp(lines[n][0], "pack"))
            bad = say(file, "is no list of packs");
        else
            names[n] = lines[n][1], n++;
    }
    if (!bad) {
        names_label(said, sizeof said, names, n);
        if (!n || strcmp(said, label))
            bad = say(label, "is not what the list has: %s", said);
    }
    for (int i = 0; !bad && i < n; i++)
        bad = command(6, lines[i]);
    free(t);
    return bad;
}

int main(int argc, char **argv)
{
    char text[100];
    int bad = 0;
#ifndef SW_TEST
    static char *none[] = { NULL };
    extern char **environ;
    if (geteuid() != 0)
        return say(NULL, "needs root: scpt starts it");
    environ = none;
    setenv("PATH", "/bin:/sbin", 1);
    setenv("HOME", "/root", 1);
#endif
    umask(022);
    signal(SIGHUP, SIG_IGN);            /* a window closed: finish what was begun */
    const char *token = argc < 3 ? "" : argv[argc - 1];
    if (!plain_name(token) || strlen(token) > 40)
        return say(NULL, "is a part of scpt: use that");
    snprintf(work, sizeof work, "%s", sys_path(STATE "/work"));
    if (make_dirs(sys_path(STATE "/installed"), 0755) || make_dirs(sys_path(STATE "/serial"), 0755) ||
        make_dirs(sys_path(STATE "/previous"), 0700))
        return 1;
    /* One at a time. */
    struct flock lk;
    memset(&lk, 0, sizeof lk);
    lk.l_type = F_WRLCK;
    int fd = open(sys_path(STATE "/lock"), O_RDWR | O_CREAT, 0600);
    if (fd < 0 || (fcntl(fd, F_SETLK, &lk) != 0 && (errno == EACCES || errno == EAGAIN)))
        return say(NULL, "the Software Center is installing something else at this moment");
    /* (STATE/result and /log are the other one's until it ends) */
    int log = open(sys_path(STATE "/log"), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (log >= 0) {
        fflush(stdout);
        dup2(log, 1);
        dup2(log, 2);
        close(log);
    }
    if (argc == 5 && !strcmp(argv[1], "install"))
        bad = do_install(argv[2], argv[3]);
    else
        bad = command(argc - 2, argv + 1);
    remove_tree(work);                  /* also after a failure: the disk may be full */
    fflush(stdout);
    snprintf(text, sizeof text, "%s %d\n", token, bad != 0);
    write_file(sys_path(STATE "/result"), text, strlen(text), 0644);
    return bad != 0;
}
