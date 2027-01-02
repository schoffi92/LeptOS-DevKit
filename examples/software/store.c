/* store.c - see store.h. */
#include "store.h"

#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

const char *sys_path(const char *fmt, ...)
{
    char p[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(p, sizeof p, fmt, ap);
    va_end(ap);
    if (n >= (int)sizeof p) {
        say(NULL, "a path is too long");
        exit(1);
    }
#ifdef SW_TEST
    if (getenv("SW_ROOT"))
        return path("%s%s", getenv("SW_ROOT"), p);
#endif
    return path("%s", p);
}

/* ---- Sources ------------------------------------------------------------- */

int url_ok(const char *u)
{
    static const char *const starts[] = { "https://", "http://127.0.0.1:", "http://127.0.0.1/", "http://localhost:",
                                          "http://localhost/" };
    size_t ok = 0;
    for (size_t i = 0; i < sizeof starts / sizeof *starts; i++)
        ok |= !strncmp(u, starts[i], strlen(starts[i])) && u[strlen(starts[i])];
    /* Whoever reads it should see where it goes: no user@, no odd characters. */
    for (; *u; u++)
        if (*u <= ' ' || *u > '~' || strchr("@\"'\\<>`", *u))
            return 0;
    return ok != 0;
}

static int text_ok(const char *s)
{
    for (; *s; s++)
        if ((unsigned char)*s < ' ' || *s == 127)
            return 0;
    return 1;
}

static int ref_ok(const char *s)
{
    if (*s == '-' || strstr(s, "..") || strstr(s, "//"))
        return 0;
    for (; *s; s++)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || strchr("._+-/*", *s)))
            return 0;
    return 1;
}

int source_parse(const char *text, struct source *s, char *why, size_t size)
{
    struct { const char *key; char *to; size_t size; } f[] = {
        { "name", s->name, sizeof s->name }, { "title", s->title, sizeof s->title },
        { "url", s->url, sizeof s->url }, { "type", s->type, sizeof s->type },
        { "app_key", s->app_key, sizeof s->app_key }, { "system_key", s->system_key, sizeof s->system_key },
        { "branch", s->branch, sizeof s->branch }, { "tag", s->tag, sizeof s->tag },
        { "tags", s->tags, sizeof s->tags }, { "ssh_key", s->ssh_key, sizeof s->ssh_key },
    };
    char id[17];
    const size_t nf = sizeof f / sizeof *f;
    memset(s, 0, sizeof *s);
    s->on = 1;
#define BAD(...) return snprintf(why, size, __VA_ARGS__), 1
    for (const char *l = text; *l;) {
        size_t n = strcspn(l, "\n"), k = strcspn(l, " =\n"), v = k, i;
        v += strspn(l + v, " ");
        if (n && *l != '#') {
            if (l[v] != '=')
                BAD("a line is not \"name = value\"");
            v++;
            v += strspn(l + v, " ");
            if (k == 2 && !strncmp(l, "on", 2)) {
                s->on = strncmp(l + v, "no", 2) != 0;
            } else {
                for (i = 0; i < nf; i++)
                    if (strlen(f[i].key) == k && !strncmp(l, f[i].key, k))
                        break;
                if (i == nf)
                    BAD("unknown line \"%.*s\"", (int)(k < 40 ? k : 40), l);
                if (v > n || n - v >= f[i].size)
                    BAD("%s is too long", f[i].key);
                if (*f[i].to)           /* (a title with a line break, say) */
                    BAD("%s is there twice", f[i].key);
                memcpy(f[i].to, l + v, n - v);
                f[i].to[n - v] = '\0';
            }
        }
        l += n + (l[n] == '\n');
    }
    if (!plain_name(s->name))
        BAD("the name has to be one plain word");
    if (!*s->title || !text_ok(s->title))
        BAD("no title");
    if (!url_ok(s->url))
        BAD("the address has to begin with https://");
    if (!strcmp(s->type, "packs")) {
        if (!key_id(s->app_key, id))
            BAD("no valid app key");
        if (*s->system_key && !key_id(s->system_key, id))
            BAD("the system key is not valid");
        if (!strcmp(s->app_key, s->system_key))
            BAD("apps and system updates need keys of their own");
    } else if (!strcmp(s->type, "git")) {
        if (!!*s->branch + !!*s->tag + !!*s->tags != 1 || !ref_ok(s->branch) || !ref_ok(s->tag) || !ref_ok(s->tags) ||
            strchr(s->branch, '*') || strchr(s->tag, '*'))
            BAD("a git source needs one valid branch, tag or tag pattern");
        if (*s->app_key || *s->system_key)
            BAD("a git source has no pack or system key");
        if (*s->ssh_key && (strncmp(s->ssh_key, "ssh-", 4) || !text_ok(s->ssh_key)))
            BAD("the SSH key is not valid");
    } else {
        BAD("the type has to be packs or git");
    }
#undef BAD
    return 0;
}

char *source_text(const struct source *s)
{
    char *t = must(malloc(2048));
    int n = snprintf(t, 2048, "name = %s\ntitle = %s\nurl = %s\ntype = %s\non = %s\n", s->name, s->title, s->url, s->type,
                     s->on ? "yes" : "no");
    const char *const more[][2] = { { "app_key", s->app_key }, { "system_key", s->system_key }, { "branch", s->branch },
                                    { "tag", s->tag }, { "tags", s->tags }, { "ssh_key", s->ssh_key } };
    for (int i = 0; i < 6; i++)
        if (*more[i][1])
            n += snprintf(t + n, 2048 - (size_t)n, "%s = %s\n", more[i][0], more[i][1]);
    return t;
}

int source_read(const char *name, struct source *s)
{
    char why[200], *t;
    if (!plain_name(name))
        return say(name, "is no name of a source");
    const char *p = sys_path(SOURCES "/%s.conf", name);
    if (!(t = read_file(p, 4096, NULL)))
        return say(name, errno == ENOENT ? "there is no such source (scpt source lists them)" : strerror(errno));
    int bad = source_parse(t, s, why, sizeof why);
    free(t);
    if (!bad && strcmp(s->name, name)) {
        bad = 1;
        snprintf(why, sizeof why, "it names another source, %s", s->name);
    }
    return bad ? say(p, "%s", why) : 0;
}

static int by_text(const void *a, const void *b) { return strcmp(a, b); }

/* The names in a folder with this ending, without it, sorted. */
static int names_in(const char *dir, const char *end, char names[][32], int max)
{
    int n = 0;
    DIR *d = opendir(dir);
    for (struct dirent *e; d && (e = readdir(d));) {
        size_t l = strlen(e->d_name), k = strlen(end);
        if (n < max && l > k && l - k < 32 && !strcmp(e->d_name + l - k, end) && plain_name(e->d_name)) {
            memcpy(names[n], e->d_name, l - k);
            names[n++][l - k] = '\0';
        }
    }
    if (d)
        closedir(d);
    qsort(names, (size_t)n, sizeof *names, by_text);
    return n;
}

int source_list(struct source **v)
{
    static char names[200][32];
    int n = names_in(sys_path(SOURCES), ".conf", names, 200), k = 0;
    *v = must(calloc((size_t)n + 1, sizeof **v));
    for (int i = 0; i < n; i++)
        k += source_read(names[i], &(*v)[k]) == 0;
    return k;
}

/* ---- For which LeptOS ------------------------------------------------------ */

static int fit(const cJSON *app, const char *os)
{
    const char *need = text_of(app, "needs_os"), *last = text_of(app, "last_os");
    size_t n = strlen(last);
    if (*need && version_cmp(os, need) < 0)
        return OS_TOO_OLD;
    if (n && version_cmp(os, last) > 0 && (strncmp(os, last, n) || (os[n] >= '0' && os[n] <= '9')))
        return OS_TOO_NEW;
    return *need && !n && atoi(os) != atoi(need) ? OS_MAYBE : OS_FITS;
}

/* Is a rather than b the one for this LeptOS? Of those that run, the one
   made for the newest; if none does, the one that needs the least newer. */
static int better(const cJSON *a, const cJSON *b, const char *os)
{
    int fa = fit(a, os), fb = fit(b, os), c = version_cmp(text_of(a, "needs_os"), text_of(b, "needs_os"));
    if ((fa <= OS_MAYBE) != (fb <= OS_MAYBE))
        return fa <= OS_MAYBE;
    if (fa > OS_MAYBE && (fa == OS_TOO_OLD) != (fb == OS_TOO_OLD))
        return fa == OS_TOO_OLD;
    return fa == OS_TOO_OLD ? c < 0 : c > 0;
}

/* A list can have an app several times, for several versions of LeptOS: only
   the one for ours stays, and nobody else has to think of it. */
static void choose_apps(cJSON *x)
{
    char os[32];
    cJSON *apps = cJSON_GetObjectItemCaseSensitive(x, "apps"), *a = apps ? apps->child : NULL;
    os_version(os, sizeof os);
    while (a) {
        cJSON *next = a->next, *b = apps->child;
        while (b != a && strcmp(text_of(b, "name"), text_of(a, "name")))
            b = b->next;
        if (b != a)
            cJSON_Delete(cJSON_DetachItemViaPointer(apps, better(a, b, os) ? b : a));
        a = next;
    }
}

/* ---- The index ------------------------------------------------------------ */

cJSON *index_load(const struct source *s, const char *file, int *late, char *why, size_t size)
{
    char comment[300], want[200], own[300];
    cJSON *x = NULL;
    double serial, now = (double)time(NULL);
    if (!why) {
        why = own;
        size = sizeof own;
    } else {
        own[0] = '\0';
    }
    char *t = read_file(file, INDEX_MAX, NULL);
    if (late)
        *late = 0;
    if (!t) {
        snprintf(why, size, "its list is not here yet (scpt refresh gets it)");
    } else if (!signed_by(file, NULL, s->app_key, comment, sizeof comment)) {
        snprintf(why, size, "its list is not signed with the source's key");
    } else if (!(x = cJSON_Parse(t)) || number_of(x, "format") != 1) {
        snprintf(why, size, "its list is in a format this Software Center does not know");
    } else {
        serial = number_of(x, "serial");
        snprintf(want, sizeof want, "leptos-index %s %.0f", s->name, serial);
        if (strcmp(text_of(x, "id"), s->name) || strcmp(want, comment) || serial < 1) {
            snprintf(why, size, "its list is another source's, or an altered one");
        } else if (now > number_of(x, "expires")) {
            snprintf(why, size, "its list is out of date: refresh it (or this computer's clock is wrong)");
            if (late) {
                *late = 1;
                free(t);
                return x;
            }
        } else if (now < number_of(x, "created") - 2 * 86400) {
            snprintf(why, size, "its list is from the future: this computer's clock is wrong");
        } else {
            free(t);
            choose_apps(x);
            return x;
        }
    }
    free(t);
    cJSON_Delete(x);
    if (why == own)
        say(s->name, "%s", why);
    return NULL;
}

const cJSON *index_app(const cJSON *x, const char *name)
{
    const cJSON *a;
    cJSON_ArrayForEach(a, cJSON_GetObjectItemCaseSensitive(x, "apps"))
        if (!strcmp(text_of(a, "name"), name))
            return a;
    return NULL;
}

/* ---- What is installed ---------------------------------------------------- */

/* pkg's registry: lines "name version type mountpoint packfile". A pack that
   came with LeptOS may be elsewhere than in PKG_DIR. The next line from *at
   on: 1, or 0 at the end. */
static int next_pack(const char **at, char name[32], char file[256])
{
    while (**at) {
        const char *l = *at;
        size_t n = strcspn(l, "\n");
        char one[600];
        *at += n + (l[n] == '\n');
        snprintf(one, sizeof one, "%.*s", (int)(n < 599 ? n : 599), l);
        if (*one != '#' && sscanf(one, "%31s %*s %*s %*s %255s", name, file) == 2 && plain_name(name))
            return 1;
    }
    return 0;
}

static char *registry(void) { return read_file(sys_path(PKG_DIR "/registry"), 1 << 20, NULL); }

const char *pack_file(const char *name)
{
    char have[32], file[256], *t = registry();
    const char *at = t, *p = NULL;
    while (t && !p && next_pack(&at, have, file))
        if (!strcmp(have, name))
            p = sys_path("%s", file);
    free(t);
    /* (One left out when LeptOS was installed has a line, but no file.) */
    return p && access(p, R_OK) == 0 ? p : NULL;
}

/* A pack without a record: whose is it? The source whose key signed it, or
   "". Asked again only when the file is another: each time runs minisign. */
static const char *signer_of(const char *name, const char *file, const char *version)
{
    static struct { char name[32], source[32]; struct stat st; } seen[1000];
    static int n;
    struct source *v;
    struct stat st;
    char want[200], got[300];
    int i, count;
    if (stat(file, &st) != 0)
        return "";
    for (i = 0; i < n && strcmp(seen[i].name, name); i++) {}
    if (i < n && seen[i].st.st_size == st.st_size && seen[i].st.st_mtime == st.st_mtime && seen[i].st.st_ino == st.st_ino)
        return seen[i].source;
    if (i == 1000)
        return "";
    n += i == n;
    snprintf(seen[i].name, sizeof seen[i].name, "%s", name);
    seen[i].source[0] = '\0';
    seen[i].st = st;
    snprintf(want, sizeof want, "leptos-pack %s %s", name, version);
    count = source_list(&v);
    for (int k = 0; k < count && !seen[i].source[0]; k++) {
        if (strcmp(v[k].type, "packs"))
            continue;
        int r = zip_signed(file, v[k].app_key, got, sizeof got);
        if (r < 0)
            break;
        if (r && !strcmp(got, want))
            strcpy(seen[i].source, v[k].name);
    }
    free(v);
    return seen[i].source;
}

/* The record such an app would have. */
static cJSON *shipped_read(const char *name)
{
    char version[32], file[512];
    struct source s;
    const char *p = pack_file(name);
    if (!p)
        return NULL;
    snprintf(file, sizeof file, "%s", p);
    const char *from = pack_version(name, version, sizeof version) ? signer_of(name, file, version) : "";
    if (!*from || source_read(from, &s))
        return NULL;
    char *t = zip_entry(file, "manifest.json", 1 << 20, NULL);
    cJSON *m = t ? cJSON_Parse(t) : NULL, *r = must(cJSON_CreateObject());
    free(t);
    cJSON_AddStringToObject(r, "name", name);
    cJSON_AddStringToObject(r, "source", from);
    cJSON_AddStringToObject(r, "version", version);
    cJSON_AddStringToObject(r, "form", "app");
    cJSON_AddStringToObject(r, "key", s.app_key);
    cJSON_AddStringToObject(r, "title", text_of(m, "title"));
    cJSON_Delete(m);
    return r;
}

cJSON *installed_read(const char *name)
{
    if (!plain_name(name))
        return NULL;
    char *t = read_file(sys_path(STATE "/installed/%s.json", name), 1 << 24, NULL);
    if (!t)
        return shipped_read(name);
    cJSON *r = cJSON_Parse(t);
    free(t);
    return r;
}

int removed_since(const cJSON *r)
{
    char have[32];
    return r && !strcmp(text_of(r, "form"), "app") && !pack_version(text_of(r, "name"), have, sizeof have);
}

cJSON *installed_now(const char *name)
{
    cJSON *r = installed_read(name);
    if (!removed_since(r))
        return r;
    cJSON_Delete(r);
    return NULL;
}

int installed_list(char names[][32], int max)
{
    int n = names_in(sys_path(STATE "/installed"), ".json", names, max);
    char name[32], file[256], *t = registry();
    const char *at = t;
    while (t && n < max && next_pack(&at, name, file)) {
        int there = 0;
        for (int i = 0; i < n; i++)
            there |= !strcmp(names[i], name);
        cJSON *r = there ? NULL : shipped_read(name);
        if (r)
            strcpy(names[n++], name);
        cJSON_Delete(r);
    }
    free(t);
    qsort(names, (size_t)n, sizeof *names, by_text);
    return n;
}

int pack_version(const char *name, char *v, size_t size)
{
    const char *p = pack_file(name);
    char *t = p ? zip_entry(p, "manifest.json", 1 << 20, NULL) : NULL;
    cJSON *m = t ? cJSON_Parse(t) : NULL;
    snprintf(v, size, "%s", text_of(m, "version"));
    cJSON_Delete(m);
    free(t);
    return *v != '\0';
}

void os_version(char *v, size_t size)
{
    char *t = read_file(sys_path("/etc/os-release"), 65536, NULL), *s = t;
    *v = '\0';
    while (s && strncmp(s, "VERSION_ID=", 11))
        if ((s = strchr(s, '\n')))
            s++;
    if (s) {
        s += 11;
        s += *s == '"';
        snprintf(v, size, "%.*s", (int)strcspn(s, "\"\n"), s);
    }
    free(t);
}

int os_fit(const cJSON *app)
{
    char os[32];
    os_version(os, sizeof os);
    return fit(app, os);
}

/* ---- Files below PREFIX --------------------------------------------------- */

struct item *items_add(struct items *l, const char *p)
{
    if (l->n == l->room)
        l->v = must(realloc(l->v, sizeof *l->v * (size_t)(l->room = l->room * 2 + 32)));
    struct item *i = &l->v[l->n++];
    memset(i, 0, sizeof *i);
    i->path = dup_text(p);
    return i;
}

struct item *items_find(const struct items *l, const char *p)
{
    for (int i = 0; i < l->n; i++)
        if (!strcmp(l->v[i].path, p))
            return &l->v[i];
    return NULL;
}

void items_free(struct items *l)
{
    for (int i = 0; i < l->n; i++) {
        free(l->v[i].path);
        free(l->v[i].link);
    }
    free(l->v);
    memset(l, 0, sizeof *l);
}

int prefix_path(const char *p)
{
    static const char *const tops[] = { "bin/", "sbin/", "lib/", "libexec/", "include/", "share/", "etc/", "man/",
                                        "games/" };
    for (size_t i = 0; i < sizeof tops / sizeof *tops; i++)
        if (!strncmp(p, tops[i], strlen(tops[i])))
            return plain_path(p);
    return 0;
}

int link_ok(const char *p, const char *t)
{
    int depth = 0;
    if (strlen(t) > 250)
        return 0;
    if (*t == '/') {
        if (strncmp(t, PREFIX "/", strlen(PREFIX) + 1))
            return 0;
        t += strlen(PREFIX) + 1;
    } else {
        for (; *p; p++)
            depth += *p == '/';
    }
    /* Each part of it: never above PREFIX on the way. */
    for (;;) {
        size_t n = strcspn(t, "/");
        if (!n)
            return 0;
        if (n == 2 && !strncmp(t, "..", 2))
            depth--;
        else if (!(n == 1 && *t == '.'))
            depth++;
        if (depth < 0)
            return 0;
        if (!t[n])
            return depth > 0;
        t += n + 1;
    }
}

int real_way(const char *dir, const char *p)
{
    char at[1024];
    struct stat st;
    size_t top = strlen(dir) + 1;
    if (snprintf(at, sizeof at, "%s/%s", dir, p) >= (int)sizeof at)
        return 0;
    for (char *s = at + top; (s = strchr(s, '/')); *s++ = '/') {
        *s = '\0';
        if (lstat(at, &st) != 0)
            return errno == ENOENT;     /* not there yet: nothing below either */
        if (!S_ISDIR(st.st_mode))
            return 0;
    }
    return 1;
}

void names_label(char *out, size_t size, const char *const *names, int n)
{
    size_t k = 0;
    *out = '\0';
    for (int i = 0; i < n; i++) {
        if (i == 8) {
            snprintf(out + k, size - k, ",and-%d-more", n - i);
            return;
        }
        k += (size_t)snprintf(out + k, size - k, "%s%.30s", i ? "," : "", names[i]);
    }
}

void items_of(const cJSON *rec, struct items *l)
{
    const cJSON *f;
    memset(l, 0, sizeof *l);
    cJSON_ArrayForEach(f, cJSON_GetObjectItemCaseSensitive(rec, "files")) {
        const char *p = text_of(f, "path");
        if (!prefix_path(p))
            continue;
        struct item *i = items_add(l, p);
        snprintf(i->sha, sizeof i->sha, "%s", text_of(f, "sha256"));
        i->mode = (unsigned)strtoul(text_of(f, "mode"), NULL, 8);
        if (*text_of(f, "link"))
            i->link = dup_text(text_of(f, "link"));
    }
}

/* ---- A folder as one file -------------------------------------------------
   "software-tree 1\n", then for each file "F 0755 SIZE PATH\n" and its bytes,
   for each link "L PATH\n" and "TARGET\n"; at the end "E\n". */

static int pack_dir(FILE *f, const char *dir, const char *sub, struct items *l)
{
    static char buf[65536];
    int bad = 0, n = 0, room = 0;
    char **names = NULL;
    DIR *d = opendir(*sub ? path("%s/%s", dir, sub) : dir);
    if (!d)
        return say(dir, "%s", strerror(errno));
    for (struct dirent *e; (e = readdir(d));) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        if (n == room)
            names = must(realloc(names, sizeof *names * (size_t)(room = room * 2 + 16)));
        names[n++] = dup_text(e->d_name);
    }
    closedir(d);
    for (int i = 0; i < n; i++) {
        char p[512], full[512], target[256];
        struct stat st;
        snprintf(p, sizeof p, "%s%s%s", sub, *sub ? "/" : "", names[i]);
        snprintf(full, sizeof full, "%s", path("%s/%s", dir, p));
        if (bad)
            break;
        if (lstat(full, &st) != 0) {
            bad = say(full, "%s", strerror(errno));
        } else if (S_ISDIR(st.st_mode)) {
            bad = pack_dir(f, dir, p, l);
        } else if (!prefix_path(p)) {
            bad = say(p, "is no file an app may put in " PREFIX);
        } else if (l->n >= TREE_MAX) {
            bad = say(dir, "has too many files");
        } else if (S_ISLNK(st.st_mode)) {
            ssize_t k = readlink(full, target, sizeof target - 1);
            target[k < 0 ? 0 : k] = '\0';
            if (!link_ok(p, target) || strchr(target, '\n')) {
                bad = say(p, "is a link that leads out of " PREFIX ": %s", target);
            } else {
                items_add(l, p)->link = dup_text(target);
                fprintf(f, "L %s\n%s\n", p, target);
            }
        } else if (!S_ISREG(st.st_mode)) {
            bad = say(p, "is neither a file nor a link");
        } else {
            struct item *it = items_add(l, p);
            unsigned long long left = (unsigned long long)st.st_size;
            FILE *in = fopen(full, "rb");
            it->mode = st.st_mode & 0111 ? 0755 : 0644;
            fprintf(f, "F %04o %llu %s\n", it->mode, left, p);
            while (in && left) {
                size_t k = fread(buf, 1, left < sizeof buf ? (size_t)left : sizeof buf, in);
                if (!k || fwrite(buf, 1, k, f) != k)
                    break;
                left -= k;
            }
            if (in)
                fclose(in);
            if (!in || left || hash_file(full, it->sha) != 0)
                bad = say(full, "cannot be read, or the disk is full");
        }
    }
    for (int i = 0; i < n; i++)
        free(names[i]);
    free(names);
    return bad;
}

int tree_pack(const char *from, const char *file, struct items *l)
{
    char dir[512];                      /* from may be path()'s, whose buffers pack_dir uses again */
    snprintf(dir, sizeof dir, "%s", from);
    FILE *f = fopen(file, "wb");
    if (!f)
        return say(file, "%s", strerror(errno));
    memset(l, 0, sizeof *l);
    fprintf(f, "software-tree 1\n");
    int bad = pack_dir(f, dir, "", l);
    fprintf(f, "E\n");
    if ((ferror(f) | (fclose(f) != 0)) && !bad)
        bad = say(file, "cannot be written: is the disk full?");
    if (!bad && !l->n)
        bad = say(dir, "there are no files in it");
    return bad;
}

static int get_line(FILE *f, char *s, int size)
{
    if (!fgets(s, size, f) || !strchr(s, '\n'))
        return 0;
    *strchr(s, '\n') = '\0';
    return 1;
}

int tree_unpack(const char *file, const char *dir, struct items *l)
{
    static char buf[65536];
    char line[600], target[300], to[512], p[300];
    int bad = 0, end = 0;
    FILE *f = fopen(file, "rb");
    memset(l, 0, sizeof *l);
    if (!f)
        return say(file, "%s", strerror(errno));
    if (!get_line(f, line, sizeof line) || strcmp(line, "software-tree 1"))
        bad = 1;
    while (!bad && !end && get_line(f, line, sizeof line)) {
        unsigned mode = 0;
        unsigned long long left = 0;
        int at = 0;
        if ((end = !strcmp(line, "E")))
            break;
        if (line[0] == 'L' && line[1] == ' ')
            at = 2;
        else if (sscanf(line, "F %o %llu %n", &mode, &left, &at) != 2)
            at = 0;
        if (!at || !prefix_path(line + at) || l->n >= TREE_MAX || items_find(l, line + at)) {
            bad = 1;
            break;
        }
        snprintf(p, sizeof p, "%s", line + at);
        snprintf(to, sizeof to, "%s", path("%s/%s", dir, p));
        /* A link of its own could lead it out of dir. */
        if (!real_way(dir, p)) {
            bad = say(p, "is below a link, not a folder");
            break;
        }
        *strrchr(to, '/') = '\0';
        if ((bad = make_dirs(to, 0700)))
            break;
        to[strlen(to)] = '/';
        if (line[0] == 'L') {
            if (!get_line(f, target, sizeof target) || !link_ok(p, target) || symlink(target, to) != 0)
                bad = 1;
            else
                items_add(l, p)->link = dup_text(target);
            continue;
        }
        FILE *out = fopen(to, "wbx");
        while (out && left) {
            size_t k = fread(buf, 1, left < sizeof buf ? (size_t)left : sizeof buf, f);
            if (!k || fwrite(buf, 1, k, out) != k)
                break;
            left -= k;
        }
        if (!out || (fclose(out) != 0) | (left != 0)) {
            bad = 1;
            break;
        }
        struct item *it = items_add(l, p);
        it->mode = mode & 0111 ? 0755 : 0644;
        bad = hash_file(to, it->sha) != 0;
    }
    fclose(f);
    return bad || !end || !l->n ? say(file, "is damaged, or the disk is full") : 0;
}
