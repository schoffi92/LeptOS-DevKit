/*
 * scpt - the software center package tool: finds, installs and updates apps,
 * and LeptOS itself, from the sources in /etc/software/sources
 * (docs/software-center.md).
 *
 * It runs as you, and so does everything that comes from a source, building
 * it included. What only root can do goes to software-root, through sudo,
 * which asks for your password.
 */
#include "scpt.h"

#include <curl/curl.h>
#include <errno.h>
#include <pwd.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifndef SW_TEST
#include <lept/rootrun.h>
#endif

const char *program = "scpt";
int plain, yes;

static const char usage_text[] =
    "usage: scpt COMMAND ...\n"
    "\n"
    "  search [WORD...]             the apps of all sources\n"
    "  info APP                     about one of them\n"
    "  install [--local] APP...     install it: as an app, or into /usr/local\n"
    "  remove APP...\n"
    "  undo APP                     back to the version before\n"
    "  list                         what is installed from the sources\n"
    "\n"
    "  refresh [SOURCE]             get the sources' lists anew\n"
    "  updates                      what is newer there: apps, git sources, LeptOS\n"
    "  upgrade [APP...]             install the newer apps\n"
    "  system [--patches|VERSION]   update LeptOS: to the newest version, the newest\n"
    "                               patch of this one, or to VERSION\n"
    "\n"
    "  source                       the list of sources\n"
    "  source add URL KEY [SYSTEM-KEY]\n"
    "  source add-git NAME URL --branch B | --tag T | --tags 'v*' [--ssh-key FILE]\n"
    "  source remove|on|off|new-key NAME\n"
    "  log SOURCE                   what is new in a git source\n"
    "  build SOURCE [--again]       build a git source and install it\n"
    "\n"
    "  -y        do not ask (sudo still asks for your password)\n"
    "  APP may be SOURCE/APP. KEY is a minisign public key, or its file.\n";

/* ---- Bits ----------------------------------------------------------------- */

const char *cache(const char *fmt, ...)
{
    static char home[300];
    char p[512];
    if (!*home) {
        const char *h = getenv("HOME");
        struct passwd *pw = h && *h == '/' ? NULL : getpwuid(getuid());
        snprintf(home, sizeof home, "%s/.cache/software", pw ? pw->pw_dir : h && *h == '/' ? h : "/tmp");
    }
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(p, sizeof p, fmt, ap);
    va_end(ap);
    return path("%s/%s", home, p);
}

int ask(const char *question)
{
    char a[20];
    if (yes)
        return 1;
    printf(plain ? "@ask\t%s\n" : "%s [y/N] ", question);
    fflush(stdout);
    if (!fgets(a, sizeof a, stdin)) {
        putchar('\n');
        return 0;
    }
    return a[0] == 'y' || a[0] == 'Y';
}

int as_root(int n, const char *const *words)
{
    char token[40], want[50], out[2000] = "", *t, *v[16];
    int k = 0;
    snprintf(token, sizeof token, "t%lx%lx", (unsigned long)time(NULL), (unsigned long)getpid());
#ifdef SW_TEST
    v[k++] = "./software-root";
#else
    v[k++] = "/apps/software/bin/software-root";
#endif
    for (int i = 0; i < n && k < 14; i++)
        v[k++] = (char *)words[i];
    v[k++] = token;                     /* last: the password prompt shows the beginning */
    v[k] = NULL;
    fflush(stdout);
#ifdef SW_TEST
    run(NULL, -1, v);
#else
    /* (sudo itself wants a terminal; the window has none) */
    if (root_run(v, out, sizeof out) < 0)
        snprintf(out, sizeof out, "%s\n", strerror(errno));
#endif
    /* sudo does not tell how it ended; the result file does. */
    snprintf(want, sizeof want, "%s 0\n", token);
    t = read_file(sys_path(STATE "/result"), 200, NULL);
    int bad = !t || strcmp(t, want);
    if (t && !strncmp(t, token, strlen(token))) {
        char *log = read_file(sys_path(STATE "/log"), 1 << 24, NULL);
        fputs(log ? log : "", bad ? stderr : stdout);
        fflush(stdout);
        free(log);
    } else {
        fputs(out, stderr);
        say(NULL, "nothing was changed");
    }
    free(t);
    return bad;
}

/* One word on a line of its own, without what a terminal would act on. */
static void put_text(const char *s, const char *end)
{
    for (; *s; s++)
        putchar((unsigned char)*s < ' ' || *s == 127 ? ' ' : *s);
    fputs(end, stdout);
}

/* ---- Downloads -------------------------------------------------------------- */

struct load { FILE *f; const char *name; unsigned long long have, max, full; int shown; };

static size_t on_data(char *d, size_t a, size_t b, void *u)
{
    struct load *l = u;
    size_t n = a * b;
    if (l->have + n > l->max)
        return 0;                       /* more than it should be: stop */
    l->have += n;
    int pct = l->full ? (int)(l->have * 100 / l->full) : 0;
    if (l->full && pct != l->shown && (plain || isatty(1))) {
        l->shown = pct;
        printf(plain ? "@progress\t%s\t%d\n" : "\r%s: %d%% ", l->name, pct);
        fflush(stdout);
    }
    return fwrite(d, 1, n, l->f);
}

/* url into file, which it goes on with if part of it is there. size: how long
   it has to be, or 0 (then at most max). 0, or an HTTP status or -1, told
   unless quiet. */
static int fetch(const char *url, const char *file, const char *name, unsigned long long size, unsigned long long max,
                 int quiet)
{
    char err[CURL_ERROR_SIZE] = "";
    struct stat st;
    long status = 0;
    struct load l = { NULL, name, 0, size ? size : max, size, -1 };
    if (size && stat(file, &st) == 0 && (unsigned long long)st.st_size < size)
        l.have = (unsigned long long)st.st_size;
    CURL *c = curl_easy_init();
    if (!c || !(l.f = fopen(file, l.have ? "ab" : "wb"))) {
        say(file, "%s", strerror(errno));
        if (c)
            curl_easy_cleanup(c);
        return -1;
    }
    curl_easy_setopt(c, CURLOPT_URL, url);
    /* https alone, also after a redirect; http only on this computer itself. */
    curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, strncmp(url, "https:", 6) ? "http" : "https");
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "https");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "scpt/1");
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 20L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 100L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 60L);
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, err);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &l);
    if (l.have)
        curl_easy_setopt(c, CURLOPT_RESUME_FROM_LARGE, (curl_off_t)l.have);
    CURLcode r = curl_easy_perform(c);
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(c);
    if (fclose(l.f) != 0 && r == CURLE_OK)
        r = CURLE_WRITE_ERROR;
    if (l.shown >= 0 && !plain)
        printf("\r%*s\r", (int)strlen(name) + 8, "");
    if (r == CURLE_OK && size && l.have != size) {
        if (!quiet)
            say(name, "the download is incomplete, or not what the source's list says");
        return -1;
    }
    if (r != CURLE_OK) {
        if (!quiet)
            say(name, "not downloaded: %s (%s)", r == CURLE_WRITE_ERROR ? "it is too long, or the disk is full" :
                *err ? err : curl_easy_strerror(r), url);
        return status >= 400 ? (int)status : -1;
    }
    return 0;
}

/* The file an entry of an index describes, into the cache: its path, or NULL.
   A download that was cut off goes on; one that is wrong starts once anew. */
static const char *fetch_listed(const struct source *s, const cJSON *index, const cJSON *entry, const char *base_key)
{
    static char p[512];
    char url[700], hex[65];
    const char *file = text_of(entry, "file"), *sha = text_of(entry, "sha256"), *base = text_of(index, base_key);
    const char *last = strrchr(file, '/');
    double size = number_of(entry, "size");
    if (strlen(sha) != 64 || !plain_path(file) || size < 1 || size > 4e9) {
        say(s->name, "its list is damaged");
        return NULL;
    }
    if (*base && !url_ok(base)) {
        say(s->name, "its list names no valid address");
        return NULL;
    }
    snprintf(url, sizeof url, "%s%s", *base ? base : s->url, *base && last ? last + 1 : file);
    snprintf(p, sizeof p, "%s", cache("%s/files/%s", s->name, sha));
    if (make_dirs(cache("%s/files", s->name), 0700))
        return NULL;
    if (hash_file(p, hex) == 0 && !strcmp(hex, sha))
        return p;
    for (int i = 0; i < 2; i++) {
        struct stat st;
        int part = stat(p, &st) == 0 && st.st_size > 0 && (double)st.st_size < size;
        if (!part)
            unlink(p);
        int r = fetch(url, p, last ? last + 1 : file, (unsigned long long)size, 0, part);
        if (r == 0 && hash_file(p, hex) == 0 && !strcmp(hex, sha))
            return p;
        if (r == 0 || part)
            unlink(p);                  /* wrong, or the server cannot go on: from the start */
        if (r != 0 && !part)
            return NULL;
    }
    say(file, "the server sends another file than the source's list says: it is not used");
    return NULL;
}

/* ---- Sources ------------------------------------------------------------------ */

static cJSON *load(const struct source *s, char *why, size_t size)
{
    return index_load(s, cache("%s/index.json", s->name), NULL, why, size);
}

static int refresh_packs(const struct source *s)
{
    char f[512], sig[520], id[17];
    int late = 0;
    snprintf(f, sizeof f, "%s", cache("%s/new/index.json", s->name));
    snprintf(sig, sizeof sig, "%s.minisig", f);
    if (make_dirs(cache("%s/new", s->name), 0700) || fetch(path("%sindex.json", s->url), f, s->name, 0, INDEX_MAX, 0) ||
        fetch(path("%sindex.json.minisig", s->url), sig, s->name, 0, 4096, 0))
        return 1;
    if (!signed_by(f, NULL, s->app_key, NULL, 0)) {
        if (fetch(path("%sapp-key.new", s->url), cache("%s/new/app-key.new", s->name), s->name, 0, 1024, 1) == 0)
            return say(s->name, "it has a new key: scpt source new-key %s", s->name);
        return say(s->name, "its list is not signed with the source's key: the one from before stays");
    }
    cJSON *x = index_load(s, f, NULL, NULL, 0);
    if (!x)
        return 1;
    char why[10];
    cJSON *old = index_load(s, cache("%s/index.json", s->name), &late, why, sizeof why);
    int bad = 0;
    if (old && number_of(x, "serial") < number_of(old, "serial"))
        bad = say(s->name, "the server sends an older list than before: the newer one stays");
    else if (rename(sig, cache("%s/index.json.minisig", s->name)) || rename(f, cache("%s/index.json", s->name)))
        bad = say(s->name, "%s", strerror(errno));
    if (!bad && *s->system_key && *text_of(x, "system_key") && strcmp(text_of(x, "system_key"), s->system_key) &&
        key_id(text_of(x, "system_key"), id))
        say(s->name, "it has a new key for system updates, %s: scpt source new-key %s", id, s->name);
    cJSON_Delete(old);
    cJSON_Delete(x);
    return bad;
}

static int cmd_refresh(const char *name)
{
    struct source *v;
    int n = source_list(&v), bad = 0, found = 0;
    for (int i = 0; i < n; i++) {
        if (name ? strcmp(name, v[i].name) : !v[i].on)
            continue;
        found = 1;
        int r = strcmp(v[i].type, "git") ? refresh_packs(&v[i]) : git_refresh(&v[i]);
        if (!r)
            printf("%s: the list is up to date\n", v[i].name);
        bad |= r;
    }
    free(v);
    if (!found)
        return say(name, name ? "there is no such source" : "there are no sources yet (scpt source add)");
    return bad;
}

static const char warning[] =
    "Apps have all the rights of whoever starts them: add only sources you trust.\n";

static int source_new(struct source *s, const char *question)
{
    char why[200], *t = source_text(s);
    struct source check;
    int bad = source_parse(t, &check, why, sizeof why) ? say(s->name, "%s", why) : 0;
    /* It has to say what the user was shown, no more. */
    if (!bad && (strcmp(s->url, check.url) || strcmp(s->type, check.type) || strcmp(s->app_key, check.app_key) ||
                 strcmp(s->system_key, check.system_key) || strcmp(s->ssh_key, check.ssh_key)))
        bad = say(s->name, "its name or title is not valid");
    if (!bad && access(sys_path(SOURCES "/%s.conf", s->name), F_OK) == 0)
        bad = say(s->name, "is a source already");
    if (!bad)
        bad = !ask(question);
    const char *f = cache("source.conf");
    bad = bad || make_dirs(cache("%s", s->name), 0700) || write_file(f, t, strlen(t), 0600) || ROOT("source-put", s->name, f);
    free(t);
    return bad ? say(s->name, "not added") : 0;
}

static int source_add(int n, char **v)
{
    struct source s;
    char *t, id[17], id2[17];
    memset(&s, 0, sizeof s);
    s.on = 1;
    strcpy(s.type, "packs");
    snprintf(s.url, sizeof s.url, "%s%s", v[0], *v[0] && v[0][strlen(v[0]) - 1] == '/' ? "" : "/");
    if (strlen(v[0]) > 290 || !url_ok(s.url))
        return say(v[0], "the address has to begin with https://");
    if (!key_line(v[1], s.app_key) || (n > 2 && !key_line(v[2], s.system_key)))
        return say(v[!key_line(v[1], s.app_key) ? 1 : 2], "is no minisign public key, nor a file with one");
    /* Its name and title are in its list. */
    const char *f = cache("adding/index.json");
    if (make_dirs(cache("adding"), 0700) || fetch(path("%sindex.json", s.url), f, "index.json", 0, INDEX_MAX, 0) ||
        fetch(path("%sindex.json.minisig", s.url), cache("adding/index.json.minisig"), "index.json.minisig", 0, 4096, 0))
        return 1;
    if (!signed_by(f, NULL, s.app_key, NULL, 0))
        return say(v[0], "its list is not signed with this key");
    t = read_file(f, INDEX_MAX, NULL);
    cJSON *x = t ? cJSON_Parse(t) : NULL;
    free(t);
    snprintf(s.name, sizeof s.name, "%s", text_of(x, "id"));
    snprintf(s.title, sizeof s.title, "%s", text_of(x, "title"));
    for (char *c = s.title; *c; c++)    /* one line of the source's .conf */
        if ((unsigned char)*c < ' ' || *c == 127)
            *c = ' ';
    cJSON_Delete(x);
    if (!plain_name(s.name))
        return say(v[0], "its list has no valid name");
    if (!(x = index_load(&s, f, NULL, NULL, 0)))
        return 1;
    printf("Source:      %s\nTitle:       ", s.name);
    put_text(s.title, "\n");
    key_id(s.app_key, id);
    printf("Address:     %s\nApp key:     %s\n", s.url, id);
    if (*s.system_key && key_id(s.system_key, id2))
        printf("System key:  %s (it may offer updates of LeptOS itself)\n", id2);
    printf("Apps:        %d\n%s", cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(x, "apps")), warning);
    cJSON_Delete(x);
    return source_new(&s, "Add this source?") || refresh_packs(&s);
}

static int source_add_git(int n, char **v)
{
    struct source s;
    memset(&s, 0, sizeof s);
    s.on = 1;
    strcpy(s.type, "git");
    snprintf(s.name, sizeof s.name, "%s", v[0]);
    snprintf(s.title, sizeof s.title, "%s", v[0]);
    snprintf(s.url, sizeof s.url, "%s", v[1]);
    for (int i = 2; i < n; i += 2) {
        char *to = NULL;
        size_t size = sizeof s.branch;
        if (i + 1 == n)
            return say(v[i], "a word is missing after it");
        if (!strcmp(v[i], "--branch"))    to = s.branch;
        else if (!strcmp(v[i], "--tag"))  to = s.tag;
        else if (!strcmp(v[i], "--tags")) to = s.tags;
        else if (!strcmp(v[i], "--ssh-key")) {
            char *t = read_file(v[i + 1], 4096, NULL);
            if (!t)
                return say(v[i + 1], "%s", strerror(errno));
            snprintf(s.ssh_key, sizeof s.ssh_key, "%.*s", (int)strcspn(t, "\r\n"), t);
            free(t);
            continue;
        }
        if (!to || strlen(v[i + 1]) >= size)
            return say(v[i], "unknown, or too long");
        strcpy(to, v[i + 1]);
    }
    printf("Source:      %s\nAddress:     %s\nFollows:     %s %s\nSigned with: %s\n%s", s.name, s.url,
           *s.branch ? "branch" : *s.tag ? "tag" : "the newest tag of", *s.branch ? s.branch : *s.tag ? s.tag : s.tags,
           *s.ssh_key ? "the SSH key you gave" : "nothing: you trust the address alone", warning);
    return source_new(&s, "Add this source?") || git_refresh(&s);
}

static int source_new_key(const char *name)
{
    struct source s;
    int any = 0;
    if (source_read(name, &s) || strcmp(s.type, "packs"))
        return 1;
    for (int i = 0; i < 2; i++) {
        const char *which = i ? "system" : "app", *key = i ? s.system_key : s.app_key;
        char f[512], text[200], id[17] = "?", old[17] = "?", *t;
        snprintf(f, sizeof f, "%s", cache("%s/new/%s-key.new", name, which));
        if (!*key || make_dirs(cache("%s/new", name), 0700) || fetch(path("%s%s-key.new", s.url, which), f, name, 0, 1024, 1) ||
            fetch(path("%s%s-key.new.minisig", s.url, which), path("%s.minisig", f), name, 0, 4096, 1))
            continue;
        if (!signed_by(f, NULL, key, NULL, 0))
            continue;                   /* one from long ago, or nobody's */
        t = read_file(f, 1024, NULL);
        char *l = t ? strrchr(t, ' ') : NULL;
        if (l) {
            l[1 + strcspn(l + 1, "\r\n")] = '\0';
            key_id(l + 1, id);
        }
        free(t);
        key_id(key, old);
        any = 1;
        snprintf(text, sizeof text, "%s: its %s key %s is replaced by %s, says the old key. Take it?", name, which, old, id);
        if (!ask(text) || ROOT("source-key", name, which, f))
            return 1;
    }
    return any ? cmd_refresh(name) : say(name, "it has no new key that is signed with the one you have");
}

static int cmd_source(int n, char **v)
{
    struct source *l, s;
    char id[17];
    if (n == 0 || (n == 1 && !strcmp(v[0], "list"))) {
        n = source_list(&l);
        for (int i = 0; i < n; i++) {
            if (plain) {
                printf("%s\t%s\t%s\t%s\t%s\n", l[i].name, l[i].on ? "on" : "off", l[i].type, l[i].url, l[i].title);
                continue;
            }
            printf("%-16s %s%s\n%16s %s", l[i].name, l[i].title, l[i].on ? "" : " (off)", "", l[i].url);
            if (key_id(l[i].app_key, id))
                printf("  key %s", id);
            if (key_id(l[i].system_key, id))
                printf(", system key %s", id);
            if (!strcmp(l[i].type, "git"))
                printf("  git: %s %s", *l[i].branch ? "branch" : *l[i].tag ? "tag" : "tags",
                       *l[i].branch ? l[i].branch : *l[i].tag ? l[i].tag : l[i].tags);
            putchar('\n');
        }
        free(l);
        if (!n && !plain)
            printf("There are no sources yet: scpt source add URL KEY\n");
        return 0;
    }
    if ((n == 3 || n == 4) && !strcmp(v[0], "add"))
        return source_add(n - 1, v + 1);
    if (n >= 5 && !strcmp(v[0], "add-git"))
        return source_add_git(n - 1, v + 1);
    if (n == 2 && !strcmp(v[0], "new-key"))
        return source_new_key(v[1]);
    if (n == 2 && !strcmp(v[0], "remove")) {
        if (!plain_name(v[1]) || access(sys_path(SOURCES "/%s.conf", v[1]), F_OK) != 0)
            return say(v[1], "there is no such source");
        if (ROOT("source-remove", v[1]))
            return say(v[1], "not removed");
        return remove_tree(cache("%s", v[1]));
    }
    if (n == 2 && (!strcmp(v[0], "on") || !strcmp(v[0], "off"))) {
        if (source_read(v[1], &s))
            return 1;
        s.on = !strcmp(v[0], "on");
        char *t = source_text(&s);
        const char *f = cache("source.conf");
        int bad = make_dirs(cache("%s", s.name), 0700) || write_file(f, t, strlen(t), 0600) || ROOT("source-put", s.name, f);
        free(t);
        return bad ? say(v[1], "not changed") : 0;
    }
    fputs(usage_text, stderr);
    return 2;
}

/* ---- All the lists ---------------------------------------------------------------- */

static struct source *src;
static cJSON **ix;                      /* its index, or NULL */
static int nsrc;

static void load_all(void)
{
    char why[300];
    nsrc = source_list(&src);
    ix = must(calloc((size_t)nsrc + 1, sizeof *ix));
    for (int i = 0; i < nsrc; i++)
        if (src[i].on && !strcmp(src[i].type, "packs") && !(ix[i] = load(&src[i], why, sizeof why)))
            say(src[i].name, "%s", why);
}

static void free_all(void)
{
    for (int i = 0; i < nsrc; i++)
        cJSON_Delete(ix[i]);
    free(ix);
    free(src);
}

static int has_word(const char *s, const char *w)
{
    size_t n = strlen(w);
    for (; *s; s++)
        if (!strncasecmp(s, w, n))
            return 1;
    return !n;
}

static int cmd_search(int n, char **v)
{
    int hits = 0;
    for (int i = 0; i < nsrc; i++) {
        const cJSON *a;
        cJSON_ArrayForEach(a, cJSON_GetObjectItemCaseSensitive(ix[i], "apps")) {
            int ok = 1;
            for (int k = 0; k < n; k++)
                ok &= has_word(text_of(a, "name"), v[k]) || has_word(text_of(a, "title"), v[k]) ||
                      has_word(text_of(a, "description"), v[k]) || has_word(text_of(a, "category"), v[k]);
            if (!ok)
                continue;
            hits++;
            cJSON *r = installed_now(text_of(a, "name"));
            int mine = r && !strcmp(text_of(r, "source"), src[i].name);
            printf("%s/%s %s%s%s%s\n    ", src[i].name, text_of(a, "name"), text_of(a, "version"),
                   mine ? " (installed" : "", mine && strcmp(text_of(r, "version"), text_of(a, "version")) ? ": " : "",
                   mine ? (strcmp(text_of(r, "version"), text_of(a, "version")) ? text_of(r, "version") : "") : "");
            if (mine)
                printf("    ");
            put_text(text_of(a, "title"), ": ");
            put_text(text_of(a, "description"), "\n");
            cJSON_Delete(r);
        }
    }
    return hits ? 0 : say(NULL, "nothing found");
}

/* APP or SOURCE/APP: its place in ix, or -1, told. An installed app's own
   source goes first. */
static int find_app(const char *what, const cJSON **app)
{
    const char *slash = strchr(what, '/'), *name = slash ? slash + 1 : what;
    char own[32] = "";
    int at = -1, n = 0;
    cJSON *r = installed_now(name);
    if (!slash)
        snprintf(own, sizeof own, "%s", text_of(r, "source"));
    cJSON_Delete(r);
    for (int i = 0; i < nsrc; i++) {
        const cJSON *a = index_app(ix[i], name);
        if (!a || (slash && (strlen(src[i].name) != (size_t)(slash - what) || strncmp(src[i].name, what, (size_t)(slash - what)))))
            continue;
        if (*own && strcmp(own, src[i].name))
            continue;
        at = i;
        *app = a;
        n++;
    }
    if (n > 1) {
        say(name, "several sources have it; name one:");
        for (int i = 0; i < nsrc; i++)
            if (index_app(ix[i], name))
                fprintf(stderr, "  %s/%s\n", src[i].name, name);
        return -1;
    }
    if (!n)
        say(what, *own ? "its source, %s, does not have it any more" : "no source has it (scpt search; scpt refresh)", own);
    return n == 1 ? at : -1;
}

static int cmd_info(const char *what)
{
    static const char *const f[][2] = { { "Title", "title" }, { "Version", "version" }, { "By", "company" },
                                        { "Category", "category" }, { "About", "description" }, { "New", "changes" },
                                        { "Needs LeptOS", "needs_os" }, { "Up to LeptOS", "last_os" } };
    const cJSON *a;
    int i = find_app(what, &a);
    if (i < 0)
        return 1;
    printf("%-13s %s/%s\n", "App:", src[i].name, text_of(a, "name"));
    for (int k = 0; k < 8; k++)
        if (*text_of(a, f[k][1])) {
            printf("%s:%*s", f[k][0], 13 - (int)strlen(f[k][0]), "");
            put_text(text_of(a, f[k][1]), "\n");
        }
    printf("%-13s %.1f MB\n%-13s %s\n", "Size:", number_of(a, "size") / 1e6, "Installs:",
           flag_of(a, "system") ? "as an app, or into " PREFIX " (--local)" : "as an app");
    cJSON *r = installed_now(text_of(a, "name"));
    if (r)
        printf("%-13s %s, %s\n", "Installed:", text_of(r, "version"),
               strcmp(text_of(r, "form"), "app") ? "in " PREFIX : "as an app");
    cJSON_Delete(r);
    return 0;
}

static int cmd_list(void)
{
    static char names[1000][32];
    int n = installed_list(names, 1000);
    for (int i = 0; i < n; i++) {
        cJSON *r = installed_read(names[i]);
        const char *form = strcmp(text_of(r, "form"), "app") ? PREFIX : "app";
        char have[32] = "";
        /* Taken away or replaced by pkg itself? */
        if (!strcmp(form, "app") && (!pack_version(names[i], have, sizeof have) || strcmp(have, text_of(r, "version"))))
            form = *have ? "app, changed with pkg" : "removed with pkg";
        else if (flag_of(r, "unfinished"))
            form = "not completely installed";
        printf(plain ? "%s\t%s\t%s\t%s\n" : "%-16s %-10s %-16s %s\n", names[i], text_of(r, "version"),
               text_of(r, "source"), form);
        cJSON_Delete(r);
    }
    return 0;
}

/* ---- Installing --------------------------------------------------------------------- */

struct job { int at; const cJSON *app; int local; };
static struct job jobs[200];
static int njobs;

/* An app, and the library packs it needs that are not there, before it. */
static int plan(int at, const cJSON *a, int local, int depth)
{
    const cJSON *n, *b, *g;
    char os[32];
    const char *name = text_of(a, "name"), *need = text_of(a, "needs_os");
    int fit = os_fit(a);
    for (int i = 0; i < njobs; i++)
        if (jobs[i].app == a)
            return 0;
    os_version(os, sizeof os);
    if (fit == OS_TOO_OLD)
        return say(name, "needs LeptOS %s; this is %s (scpt system updates it)", need, os);
    if (fit == OS_TOO_NEW)
        return say(name, "runs on LeptOS up to %s; this is %s", text_of(a, "last_os"), os);
    if (fit == OS_MAYBE)
        printf("%s is made for LeptOS %s and may not run on %s.\n", name, need, os);
    if (local && !flag_of(a, "system"))
        return say(name, "is not made for " PREFIX ": install it as an app");
    if (depth > 10 || njobs == 200)
        return say(name, "needs too many others");
    cJSON_ArrayForEach(n, cJSON_GetObjectItemCaseSensitive(a, "needs")) {
        const char *so = cJSON_IsString(n) ? n->valuestring : "";
        int found = !plain_name(so) || access(sys_path("/lib/%s", so), F_OK) == 0;
        /* From the same source only: its key is the one you trusted for this. */
        cJSON_ArrayForEach(b, cJSON_GetObjectItemCaseSensitive(ix[at], "apps"))
            cJSON_ArrayForEach(g, cJSON_GetObjectItemCaseSensitive(b, "provides"))
                if (!found && cJSON_IsString(g) && !strcmp(g->valuestring, so)) {
                    if (plan(at, b, 0, depth + 1))
                        return 1;
                    found = 1;
                }
        if (!found)
            return say(name, "needs %s, which neither LeptOS nor its source has", so);
    }
    jobs[njobs++] = (struct job){ at, a, local };
    return 0;
}

static int run_jobs(void)
{
    char *text = must(malloc(200 * 1340)), label[400];
    const char *names[200];
    double size = 0;
    size_t n = 0;
    int bad = 0;
    if (!njobs) {
        free(text);
        return 0;
    }
    printf("To install:\n");
    for (int i = 0; i < njobs; i++) {
        printf("  %s/%s %s%s\n", src[jobs[i].at].name, text_of(jobs[i].app, "name"), text_of(jobs[i].app, "version"),
               jobs[i].local ? ", into " PREFIX : "");
        size += number_of(jobs[i].app, "size");
    }
    printf(size < 1e6 ? "%.0f KB to download at most.\n" : "%.1f MB to download at most.\n",
           size < 1e6 ? size / 1e3 + 0.5 : size / 1e6);
    if (!ask("Go on?")) {
        free(text);
        return 1;
    }
    for (int i = 0; !bad && i < njobs; i++) {
        const struct source *s = &src[jobs[i].at];
        const char *f = fetch_listed(s, ix[jobs[i].at], jobs[i].app, "packs_url");
        if ((bad = !f))
            break;
        names[i] = text_of(jobs[i].app, "name");
        n += (size_t)snprintf(text + n, 1340, "pack\t%.30s\t%s\t%s\t%s\t%s\n", names[i], s->name,
                              cache("%s/index.json", s->name), f, jobs[i].local ? "local" : "app");
    }
    if (!bad)
        names_label(label, sizeof label, names, njobs);
    const char *b = cache("batch");
    if (!bad)
        bad = write_file(b, text, n, 0600) || ROOT("install", label, b);
    free(text);
    for (int i = 0; i < njobs; i++) {
        const char *name = text_of(jobs[i].app, "name");
        cJSON *r = installed_read(name);
        if (!r || strcmp(text_of(r, "version"), text_of(jobs[i].app, "version")) || flag_of(r, "unfinished"))
            bad = say(name, "not installed");
        else        /* (what failed keeps its download, for the next try) */
            unlink(cache("%s/files/%s", src[jobs[i].at].name, text_of(jobs[i].app, "sha256")));
        cJSON_Delete(r);
    }
    return bad;
}

static int cmd_install(int n, char **v)
{
    int form = 0;                       /* 1: app, 2: local; 0: as it is, or app */
    for (int i = 0; i < n; i++) {
        const cJSON *a;
        if (!strcmp(v[i], "--local") || !strcmp(v[i], "--app")) {
            form = v[i][2] == 'l' ? 2 : 1;
            continue;
        }
        int at = find_app(v[i], &a);
        if (at < 0)
            return 1;
        cJSON *r = installed_now(text_of(a, "name"));
        int local = form ? form == 2 : r && strcmp(text_of(r, "form"), "app");
        int same = r && !strcmp(text_of(r, "version"), text_of(a, "version")) && !flag_of(r, "unfinished") &&
                   local == !!strcmp(text_of(r, "form"), "app");
        cJSON_Delete(r);
        if (same)
            printf("%s %s is installed already; it is put in again.\n", text_of(a, "name"), text_of(a, "version"));
        if (plan(at, a, local, 0))
            return 1;
    }
    return run_jobs();
}

/* ---- Updates --------------------------------------------------------------------------- */

/* Is there something newer for this record? Its place in ix, or -1. What was
   removed with pkg does not come back by itself. */
static int newer(const cJSON *r, const cJSON **a)
{
    if (removed_since(r))
        return -1;
    for (int i = 0; i < nsrc; i++)
        if (!strcmp(src[i].name, text_of(r, "source")) && (*a = index_app(ix[i], text_of(r, "name"))) &&
            version_cmp(text_of(*a, "version"), text_of(r, "version")) > 0)
            return i;
    return -1;
}

static int cmd_upgrade(int n, char **v)
{
    static char names[1000][32];
    int all = installed_list(names, 1000), bad = 0;
    for (int k = 0; k < n; k++) {
        int found = 0;
        for (int i = 0; i < all; i++)
            found |= !strcmp(names[i], v[k]);
        if (!found)
            return say(v[k], "is not installed by the Software Center");
    }
    for (int i = 0; i < all; i++) {
        const cJSON *a;
        int want = n == 0, at;
        for (int k = 0; k < n; k++)
            want |= !strcmp(names[i], v[k]);
        cJSON *r = want ? installed_read(names[i]) : NULL;
        if (r && (at = newer(r, &a)) >= 0 && (n || os_fit(a) <= OS_MAYBE))    /* (named: say why not) */
            bad |= plan(at, a, strcmp(text_of(r, "form"), "app") != 0, 0);
        cJSON_Delete(r);
    }
    if (!njobs && !bad)
        printf("The apps are up to date.\n");
    return run_jobs() || bad;
}

/* The same release: 2027.1, 2027.1a, 2027.1b. */
static int same_release(const char *a, const char *b)
{
    size_t n = strspn(a, "0123456789."), m = strspn(b, "0123456789.");
    return n == m && !strncmp(a, b, n);
}

/* The way from `os` to `to` ("": the newest there is; "-": the newest patch of
   this release) by the fewest updates of index x. How many, their entries in
   order in way[]. */
static int find_way(const cJSON *x, const char *os, const char *to, const cJSON **way, int max)
{
    const cJSON *u, *list = cJSON_GetObjectItemCaseSensitive(x, "updates");
    int total = cJSON_GetArraySize(list), n = 0, best = -1;
    const cJSON **q = must(calloc((size_t)total + 1, sizeof *q));
    int *from = must(calloc((size_t)total + 1, sizeof *from));
    /* Breadth first: q holds the updates by which each version is reached. */
    for (int at = -1; at < n; at++) {
        const char *here = at < 0 ? os : text_of(q[at], "to");
        cJSON_ArrayForEach(u, list) {
            const char *t = text_of(u, "to");
            int seen = version_cmp(t, here) <= 0;
            for (int i = 0; i < n; i++)
                seen |= !strcmp(text_of(q[i], "to"), t);
            if (seen || strcmp(text_of(u, "from"), here) || (*to == '-' && !same_release(os, t)))
                continue;
            q[n] = u;
            from[n++] = at;
        }
    }
    for (int i = 0; i < n; i++) {
        const char *t = text_of(q[i], "to");
        if (*to && *to != '-' ? !strcmp(t, to) : best < 0 || version_cmp(t, text_of(q[best], "to")) > 0)
            best = i;
    }
    int steps = 0;
    for (int i = best; i >= 0; i = from[i])
        steps++;
    if (steps > max)
        steps = 0;
    for (int i = best, k = steps; k > 0; i = from[i])
        way[--k] = q[i];
    free(q);
    free(from);
    return steps;
}

/* lines: for a program, as "scpt --plain updates" gives them. */
static void print_updates(const struct source *s, const cJSON *x, const char *os, const char *to, int lines)
{
    const cJSON *way[50];
    int n = find_way(x, os, to, way, 50);
    for (int pass = 0; pass < 2; pass++)            /* security first */
        for (int i = 0; i < n; i++) {
            int sec = !strcmp(text_of(way[i], "kind"), "security");
            if (sec != !pass)
                continue;
            if (lines) {
                printf("system\t%s\t%s\t%s\t%s\n", s->name, text_of(way[i], "from"), text_of(way[i], "to"),
                       text_of(way[i], "kind"));
                continue;
            }
            printf("%s LeptOS %s -> %s (%s): ", sec ? "!" : " ", text_of(way[i], "from"), text_of(way[i], "to"),
                   text_of(way[i], "kind"));
            put_text(text_of(way[i], "description"), "\n");
        }
}

static int cmd_updates(void)
{
    static char names[1000][32];
    char os[32];
    int all = installed_list(names, 1000);
    os_version(os, sizeof os);
    for (int i = 0; i < nsrc; i++)
        if (ix[i] && *src[i].system_key)
            print_updates(&src[i], ix[i], os, "", plain);
    for (int i = 0; i < all; i++) {
        const cJSON *a;
        cJSON *r = installed_read(names[i]);
        int at = r ? newer(r, &a) : -1;
        if (at >= 0 && os_fit(a) > OS_MAYBE)    /* not for this LeptOS: nothing to do about it */
            at = -1;
        if (at >= 0)
            printf(plain ? "app\t%s\t%s\t%s\t%s\n" : "  %s/%s %s -> %s\n", src[at].name, names[i], text_of(r, "version"),
                   text_of(a, "version"));
        cJSON_Delete(r);
    }
    for (int i = 0; i < nsrc; i++) {
        struct git_state g;
        if (!src[i].on || strcmp(src[i].type, "git") || git_state(&src[i], &g) != 1)
            continue;
        if (plain)
            printf("git\t%s\t%s\t%s\t%s\n", src[i].name, g.was_version, g.version, g.odd);
        else
            printf("  %s %s -> %s: %s %.12s, new commits: %d%s%s (scpt log %s; scpt build %s)\n", src[i].name,
                   g.was_version, g.version, g.ref, g.commit, g.changes,
                   *g.odd ? "; CAREFUL: " : "", g.odd, src[i].name, src[i].name);
    }
    return 0;
}

static int cmd_system(const char *to)
{
    const cJSON *way[50];
    char os[32], question[200];
    int at = -1, n = 0;
    os_version(os, sizeof os);
    if (to && !strcmp(to, "--patches"))
        to = "-";
    for (int i = 0; i < nsrc; i++) {
        const cJSON *w[50];
        int k = ix[i] && *src[i].system_key ? find_way(ix[i], os, to ? to : "", w, 50) : 0;
        /* Several sources: the one that leads to the newest. */
        if (k && (at < 0 || version_cmp(text_of(w[k - 1], "to"), text_of(way[n - 1], "to")) > 0)) {
            at = i;
            n = k;
            memcpy(way, w, sizeof w);
        }
    }
    if (at < 0) {
        if (to && *to != '-')
            return say(to, "no source has a way there from LeptOS %s", os);
        printf("LeptOS %s: there is no newer %s.\n", os, to ? "patch" : "version");
        return 0;
    }
    printf("LeptOS %s, updates from %s:\n", os, src[at].name);
    print_updates(&src[at], ix[at], os, to ? to : "", 0);
    for (int i = 0; i < n; i++) {
        snprintf(question, sizeof question, "Install the update to LeptOS %s (%.1f MB%s)?", text_of(way[i], "to"),
                 number_of(way[i], "size") / 1e6, flag_of(way[i], "restart") ? ", then restart" : "");
        if (!ask(question))
            return 1;
        const char *f = fetch_listed(&src[at], ix[at], way[i], "patches_url");
        if (!f)
            return 1;
        if (ROOT("update", text_of(way[i], "to"), src[at].name, cache("%s/index.json", src[at].name), f))
            return say(NULL, "LeptOS was not updated to %s", text_of(way[i], "to"));
        unlink(f);
        if (plain)
            printf("@updated\t%s\t%s\n", text_of(way[i], "to"), flag_of(way[i], "restart") ? "restart" : "");
        else
            printf("LeptOS is %s now%s\n", text_of(way[i], "to"),
                   !flag_of(way[i], "restart") ? "." : i + 1 < n ? ". Restart, then run scpt system again for the rest." :
                   ", after a restart.");
        if (flag_of(way[i], "restart"))
            break;
    }
    return 0;
}

/* For the window: an app's icon and screenshots, fetched, and where they are. */
static int cmd_pictures(const char *what)
{
    const cJSON *a, *e;
    int i = find_app(what, &a);
    if (i < 0)
        return 1;
    const cJSON *icon = cJSON_GetObjectItemCaseSensitive(a, "icon");
    const char *f = icon ? fetch_listed(&src[i], ix[i], icon, "") : NULL;
    if (f)
        printf("@icon\t%s\n", f);
    cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(a, "screenshots"))
        if ((f = fetch_listed(&src[i], ix[i], e, "")))
            printf("@picture\t%s\n", f);
    return 0;
}

/* ------------------------------------------------------------------------------------ */

static int each_root(const char *what, int n, char **v)
{
    int bad = 0;
    for (int i = 0; i < n; i++) {
        cJSON *r = installed_read(v[i]);
        cJSON_Delete(r);
        if (!r)
            bad |= say(v[i], "is not installed by the Software Center");
        else if (ROOT(what, v[i]))
            bad |= say(v[i], "not done");
    }
    return bad;
}

int main(int argc, char **argv)
{
    int n = 0, r = -1;
    set_environment();
    setvbuf(stdout, NULL, _IOLBF, 4096);        /* the window reads line by line */
    char **v = argv + 1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-y"))
            yes = 1;
        else if (!strcmp(argv[i], "--plain"))
            plain = 1;
        else
            v[n++] = argv[i];
    }
    if (geteuid() == 0)
        return say(NULL, "run it as yourself, not as root: it asks for your password when it needs to");
    umask(022);
    curl_global_init(CURL_GLOBAL_DEFAULT);
    const char *c = n ? v[0] : "";
    v++;
    n--;
    if (make_dirs(cache("%s", ""), 0700)) {
        r = 1;
    } else if (!strcmp(c, "source")) {
        r = cmd_source(n, v);
    } else if (!strcmp(c, "refresh") && n <= 1) {
        r = cmd_refresh(n ? v[0] : NULL);
    } else if (!strcmp(c, "list") && !n) {
        r = cmd_list();
    } else if ((!strcmp(c, "remove") && n > 0) || (!strcmp(c, "undo") && n == 1)) {
        r = each_root(c, n, v);
    } else if ((!strcmp(c, "log") && n == 1) || (!strcmp(c, "build") && (n == 1 || (n == 2 && !strcmp(v[1], "--again"))))) {
        struct source s;
        struct git_state g;
        r = source_read(v[0], &s) || (strcmp(s.type, "git") && say(v[0], "is no git source"));
        if (!r)
            r = *c == 'b' ? git_install(&s, n == 2) : git_state(&s, &g) < 0 || git_log(&s, &g);
    } else {
        load_all();
        if (!strcmp(c, "search"))                     r = cmd_search(n, v);
        else if (!strcmp(c, "info") && n == 1)        r = cmd_info(v[0]);
        else if (!strcmp(c, "pictures") && n == 1)    r = cmd_pictures(v[0]);
        else if (!strcmp(c, "install") && n > 0)      r = cmd_install(n, v);
        else if (!strcmp(c, "upgrade"))               r = cmd_upgrade(n, v);
        else if (!strcmp(c, "updates") && !n)         r = cmd_updates();
        else if (!strcmp(c, "system") && n <= 1)      r = cmd_system(n ? v[0] : NULL);
        free_all();
    }
    curl_global_cleanup();
    if (r < 0) {
        fputs(usage_text, stderr);
        r = 2;
    }
    return r;
}
