/*
 * mkrepo - makes a source for the Software Center out of a folder
 * (docs/software-center.md). On LeptOS and on Linux.
 *
 *   mkrepo DIR                    check everything in DIR, write and sign
 *                                 DIR/index.json
 *   mkrepo --new-key app|system NEW.key NEW.pub DIR
 *                                 the notice that the source has a new key,
 *                                 signed with the old one; then DIR/repo.json
 *                                 names the new one
 *
 * DIR/repo.json says what the source is:
 *   { "id": "example", "title": "Example apps", "days": 90,
 *     "app_key": "/home/ann/app.key", "app_pub": "/home/ann/app.pub",
 *     "system_pub": "/home/ann/system.pub" }
 * and "needs_os": "2027.1", the oldest LeptOS its apps run on (an app's own
 * in info/ goes before it);
 * and, if the packs or patches are not beside the index but elsewhere (say,
 * in a GitHub release), "packs_url" and "patches_url": "https://.../", where
 * the files are by their names alone.
 * It stays at home: it is not for the web server, though no secret is in it.
 *
 * DIR/packs/NAME.lapp       the apps, signed with the app key (PACK_KEY)
 * DIR/patches/NAME.lpatch   system updates, signed with the system key
 * DIR/info/NAME.json        more about an app: { "category", "changes",
 *                           "needs_os", "last_os", "icon", "screenshots": [...] }
 * or, by the version of LeptOS:
 * DIR/packs/2027.1/NAME.lapp      the oldest LeptOS it runs on ("needs_os").
 *                                 An app may be in several of these folders
 * DIR/info/2027.1/NAME.json       about that one; if missing, info/NAME.json
 * DIR/patches/2027.1/NAME.lpatch  the LeptOS it is put on: the patch's "from"
 *
 * Keys have no password: minisign would ask for it each time.
 */
#include "common.h"

#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

const char *program = "mkrepo";
static const char *dir;
static char app_key[512], app_pub[64], system_key[512], system_pub[64];
static char needs_os[32];               /* the source's; an app may have its own */
static int packs_apart;                 /* "packs_url": only the files' own names count there */

#define FILES_MAX 2000

/* The files in DIR/sub with this ending, sorted. */
static int by_name(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
static int list(const char *sub, const char *end, char **v)
{
    int n = 0;
    DIR *d = opendir(path("%s/%s", dir, sub));
    for (struct dirent *e; d && (e = readdir(d));) {
        size_t l = strlen(e->d_name), k = strlen(end);
        if (l > k && !strcmp(e->d_name + l - k, end) && plain_name(e->d_name) && n < FILES_MAX)
            v[n++] = dup_text(e->d_name);
    }
    if (d)
        closedir(d);
    qsort(v, (size_t)n, sizeof *v, by_name);
    return n;
}

static cJSON *read_json(const char *p)
{
    char *t = read_file(p, 1 << 22, NULL);
    cJSON *j = t ? cJSON_Parse(t) : NULL;
    if (t && !j)
        say(p, "is no valid JSON");
    free(t);
    return j;
}

/* SHA256SUMS and its signature out of a pack or a patch: signed with key?
   The trusted comment has to be `want`. */
static int check_signature(const char *file, const char *key, const char *want)
{
    char got[300] = "";
    int ok = zip_signed(file, key, got, sizeof got);
    if (ok < 0)
        return say(file, "is not signed");
    if (!ok)
        return say(file, "is not signed with this source's key");
    if (strcmp(got, want))
        return say(file, "is signed for something else: \"%s\"", got);
    return 0;
}

static void copy_text(cJSON *to, const cJSON *from, const char *key)
{
    if (*text_of(from, key))
        cJSON_AddStringToObject(to, key, text_of(from, key));
}

/* A version of LeptOS: 2027.1, 2027.1a; 2027, all of that year's. */
static int check_os(const char *where, const char *what, const char *v)
{
    size_t n = strspn(v, "0123456789.");
    if (!*v || (n && v[0] != '.' && strlen(v) < 16 && strspn(v + n, "abcdefghijklmnopqrstuvwxyz") == strlen(v + n)))
        return 0;
    return say(where, "%s is no version of LeptOS: \"%s\"", what, v);
}

static int add_file(cJSON *o, const char *rel)
{
    char hex[65];
    struct stat st;
    const char *p = path("%s/%s", dir, rel);
    if (stat(p, &st) != 0 || hash_file(p, hex) != 0)
        return say(p, "%s", strerror(errno));
    cJSON_AddStringToObject(o, "file", rel);
    cJSON_AddNumberToObject(o, "size", (double)st.st_size);
    cJSON_AddStringToObject(o, "sha256", hex);
    return 0;
}

/* What a pack needs from /lib, and what a library pack puts there. */
static void add_libs(cJSON *o, const cJSON *m)
{
    const cJSON *e;
    cJSON *needs = cJSON_AddArrayToObject(o, "needs");
    cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(m, "needs"))
        cJSON_AddItemToArray(needs, cJSON_CreateString(cJSON_IsString(e) ? e->valuestring : text_of(e, "lib")));
    if (strcmp(text_of(m, "type"), "library"))
        return;
    cJSON *gives = cJSON_AddArrayToObject(o, "provides");
    cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(m, "files")) {
        const char *p = text_of(e, "path");
        char name[256];
        if (strncmp(p, "lib/", 4))
            continue;
        snprintf(name, sizeof name, "%s", p + 4);
        cut_to_soname(name);
        cJSON_AddItemToArray(gives, cJSON_CreateString(name));
    }
}

/* A picture named in info/: it must be there; its hash is in the index. */
static int add_picture(cJSON *to, const char *key, const char *rel)
{
    cJSON *o = cJSON_CreateObject();
    if (!plain_path(rel)) {
        cJSON_Delete(o);
        return say(rel, "is no path in the source");
    }
    if (key)
        cJSON_AddItemToObject(to, key, o);
    else
        cJSON_AddItemToArray(to, o);
    return add_file(o, rel);
}

/* rel: the file, from DIR on; os: the version folder it is in, or "". */
static int add_app(cJSON *apps, const char *rel, const char *os)
{
    char want[300], p[1024], ip[1024];
    snprintf(p, sizeof p, "%s/%s", dir, rel);
    char *t = zip_entry(p, "manifest.json", 1 << 20, NULL);
    cJSON *m = t ? cJSON_Parse(t) : NULL, *o = NULL, *info = NULL;
    const cJSON *e;
    int bad = 0;
    free(t);
    const char *name = text_of(m, "name"), *version = text_of(m, "version"), *type = text_of(m, "type");
    if (!m || !plain_name(name) || strlen(name) > 10 || !*version || strlen(version) > 15 || !*type) {
        bad = say(p, "is no app pack");
        goto out;
    }
    snprintf(want, sizeof want, "leptos-pack %s %s", name, version);
    if ((bad = check_signature(p, app_pub, want)))
        goto out;
    o = cJSON_CreateObject();
    copy_text(o, m, "name");
    copy_text(o, m, "version");
    copy_text(o, m, "type");
    copy_text(o, m, "title");
    copy_text(o, m, "description");
    copy_text(o, m, "company");
    if (flag_of(m, "system") && !strcmp(type, "native-app"))
        cJSON_AddTrueToObject(o, "system");
    bad = add_file(o, rel);
    add_libs(o, m);
    snprintf(ip, sizeof ip, "%s/info/%s/%s.json", dir, os, name);
    if (!*os || access(ip, F_OK) != 0)
        snprintf(ip, sizeof ip, "%s/info/%s.json", dir, name);
    if (!bad && access(ip, F_OK) == 0) {
        info = read_json(ip);
        bad = !info;
        copy_text(o, info, "category");
        copy_text(o, info, "changes");
        bad |= check_os(ip, "needs_os", text_of(info, "needs_os")) | check_os(ip, "last_os", text_of(info, "last_os"));
        if (*os && *text_of(info, "needs_os") && strcmp(os, text_of(info, "needs_os")))
            bad = say(ip, "says LeptOS %s, but the pack is in packs/%s", text_of(info, "needs_os"), os);
        if (!*os)
            copy_text(o, info, "needs_os");
        copy_text(o, info, "last_os");
        if (*text_of(info, "icon"))
            bad |= add_picture(o, "icon", text_of(info, "icon"));
        const cJSON *shots = cJSON_GetObjectItemCaseSensitive(info, "screenshots");
        cJSON *a = shots ? cJSON_AddArrayToObject(o, "screenshots") : NULL;
        cJSON_ArrayForEach(e, shots)
            bad |= add_picture(a, NULL, cJSON_IsString(e) ? e->valuestring : "");
    }
    if (*os || (*needs_os && !*text_of(o, "needs_os")))
        cJSON_AddStringToObject(o, "needs_os", *os ? os : needs_os);
    cJSON_ArrayForEach(e, apps) {
        if (!bad && !strcmp(text_of(e, "name"), name) && !strcmp(text_of(e, "needs_os"), text_of(o, "needs_os")))
            bad = say(p, "is a second pack called %s: only one is offered for a version of LeptOS", name);
        if (!bad && packs_apart && !strcmp(strrchr(text_of(e, "file"), '/'), strrchr(rel, '/')))
            bad = say(p, "has the name of %s: with \"packs_url\" each file needs its own", text_of(e, "file"));
    }
    if (!bad) {
        cJSON_AddItemToArray(apps, o);
        o = NULL;
        printf("%-12s %-10s %s%s\n", name, version, *os ? "LeptOS " : "", os);
    }
out:
    cJSON_Delete(m);
    cJSON_Delete(o);
    cJSON_Delete(info);
    return bad;
}

static int add_update(cJSON *updates, const char *rel, const char *os)
{
    char want[300], p[1024];
    snprintf(p, sizeof p, "%s/%s", dir, rel);
    char *t = zip_entry(p, "manifest.json", 1 << 24, NULL);
    cJSON *m = t ? cJSON_Parse(t) : NULL, *o = NULL;
    const cJSON *e;
    int bad = 0;
    free(t);
    const char *from = text_of(m, "from"), *to = text_of(m, "to"), *kind = text_of(m, "kind");
    if (!m || !plain_name(from) || !plain_name(to) || !plain_name(text_of(m, "id"))) {
        bad = say(p, "is no system patch");
    } else if (!*system_pub) {
        bad = say(p, "is a system patch, but repo.json has no \"system_pub\"");
    } else if (version_cmp(from, to) >= 0) {
        bad = say(p, "goes from %s back to %s", from, to);
    } else if (*os && strcmp(os, from)) {
        bad = say(p, "is for LeptOS %s: it belongs in patches/%s", from, from);
    }
    cJSON_ArrayForEach(e, updates)
        if (!bad && !strcmp(text_of(e, "from"), from) && !strcmp(text_of(e, "to"), to))
            bad = say(p, "is a second patch from %s to %s", from, to);
    if (!bad) {
        snprintf(want, sizeof want, "leptos-patch %s %s %s", text_of(m, "id"), from, to);
        bad = check_signature(p, system_pub, want);
    }
    if (!bad) {
        o = cJSON_CreateObject();
        copy_text(o, m, "id");
        copy_text(o, m, "from");
        copy_text(o, m, "to");
        cJSON_AddStringToObject(o, "kind", !strcmp(kind, "security") || !strcmp(kind, "fix") ? kind : "other");
        copy_text(o, m, "title");
        copy_text(o, m, "description");
        cJSON_AddBoolToObject(o, "restart", flag_of(m, "reboot"));
        bad = add_file(o, rel);
        cJSON_AddItemToArray(updates, o);
        if (!bad)
            printf("%-12s %s -> %s\n", text_of(o, "kind"), from, to);
    }
    cJSON_Delete(m);
    return bad;
}

/* DIR/sub's files, then those in its folders, one for each version of LeptOS. */
static int add_all(cJSON *to, const char *sub, const char *end, int (*add)(cJSON *, const char *, const char *))
{
    static char *v[FILES_MAX], *in[FILES_MAX];
    char rel[600];
    struct stat st;
    int bad = 0, n = list(sub, end, v);
    for (int i = 0; i < n; i++) {
        snprintf(rel, sizeof rel, "%s/%s", sub, v[i]);
        bad |= add(to, rel, "");
        free(v[i]);
    }
    n = list(sub, "", v);
    for (int i = 0; i < n; i++) {
        snprintf(rel, sizeof rel, "%s/%s", sub, v[i]);
        if (stat(path("%s/%s", dir, rel), &st) == 0 && S_ISDIR(st.st_mode) && !(bad |= check_os(rel, "the folder", v[i]))) {
            int m = list(rel, end, in);
            for (int k = 0; k < m; k++) {
                snprintf(rel, sizeof rel, "%s/%s/%s", sub, v[i], in[k]);
                bad |= add(to, rel, v[i]);
                free(in[k]);
            }
        }
        free(v[i]);
    }
    return bad;
}

/* From every version in the patches there should be a way to the newest. */
static void check_ways(const cJSON *updates)
{
    const char *newest = "";
    const cJSON *e, *f;
    cJSON_ArrayForEach(e, updates)
        if (version_cmp(text_of(e, "to"), newest) > 0)
            newest = text_of(e, "to");
    cJSON_ArrayForEach(e, updates)
        for (int i = 0; i < 2; i++) {
            const char *at = text_of(e, i ? "to" : "from");
            int first = 1, on = 0;
            cJSON_ArrayForEach(f, updates) {
                if (f == e)
                    break;
                first &= strcmp(at, text_of(f, "to")) && strcmp(at, text_of(f, "from"));
            }
            /* As every patch goes up, one with a way on is enough: that
               one's end is looked at in its turn. */
            cJSON_ArrayForEach(f, updates)
                on |= !strcmp(text_of(f, "from"), at);
            if (first && !on && strcmp(at, newest))
                say(at, "warning: no patch leads on from here to %s", newest);
        }
}

static int sign(const char *file, const char *key, const char *comment)
{
    unlink(path("%s.minisig", file));
    if (RUN(NULL, -2, "minisign", "-S", "-s", (char *)key, "-m", (char *)file, "-t", (char *)comment) != 0)
        return say(file, "cannot be signed with %s (it must have no password; is minisign installed?)", key);
    return 0;
}

static int read_repo(cJSON **repo)
{
    const char *p = path("%s/repo.json", dir);
    *repo = read_json(p);
    if (!*repo)
        return say(p, "is needed: it names the source and its keys");
    snprintf(app_key, sizeof app_key, "%s", text_of(*repo, "app_key"));
    snprintf(system_key, sizeof system_key, "%s", text_of(*repo, "system_key"));
    if (!plain_name(text_of(*repo, "id")) || !*text_of(*repo, "title"))
        return say(p, "needs \"id\" (one word) and \"title\"");
    if (!key_line(text_of(*repo, "app_pub"), app_pub) || !*app_key)
        return say(p, "needs \"app_key\" and \"app_pub\", the files of the key apps are signed with");
    if (*text_of(*repo, "system_pub") && !key_line(text_of(*repo, "system_pub"), system_pub))
        return say(p, "\"system_pub\" is no public key");
    if (!strcmp(app_pub, system_pub))
        return say(p, "apps and system updates need keys of their own");
    return 0;
}

static int make_index(void)
{
    cJSON *repo, *old, *x = cJSON_CreateObject();
    char day[16], *t, comment[200];
    int bad = read_repo(&repo);
    if (bad)
        return 1;
    time_t now = time(NULL);
    /* Always more than before; the date in it is for people. */
    strftime(day, sizeof day, "%Y%m%d", gmtime(&now));
    double serial = atof(day) * 100, was;
    char *before = read_file(path("%s/index.json", dir), 1 << 26, NULL);
    old = before ? cJSON_Parse(before) : NULL;
    free(before);
    if ((was = number_of(old, "serial")) >= serial)
        serial = was + 1;
    cJSON_Delete(old);
    double days = number_of(repo, "days") > 0 ? number_of(repo, "days") : 90;
    cJSON_AddNumberToObject(x, "format", 1);
    copy_text(x, repo, "id");
    copy_text(x, repo, "title");
    bad |= check_os("repo.json", "needs_os", text_of(repo, "needs_os"));
    packs_apart = *text_of(repo, "packs_url") != '\0';
    snprintf(needs_os, sizeof needs_os, "%s", text_of(repo, "needs_os"));
    for (int i = 0; i < 2; i++) {
        const char *key = i ? "patches_url" : "packs_url", *u = text_of(repo, key);
        if (*u && (strncmp(u, "https://", 8) || u[strlen(u) - 1] != '/'))
            bad = say(key, "has to begin with https:// and end with a /");
        copy_text(x, repo, key);
    }
    if (*system_pub)                    /* (so scpt can tell that it is a new one) */
        cJSON_AddStringToObject(x, "system_key", system_pub);
    cJSON_AddNumberToObject(x, "serial", serial);
    cJSON_AddNumberToObject(x, "created", (double)now);
    cJSON_AddNumberToObject(x, "expires", (double)now + days * 86400);
    cJSON *apps = cJSON_AddArrayToObject(x, "apps"), *updates = cJSON_AddArrayToObject(x, "updates");
    bad |= add_all(apps, "packs", ".lapp", add_app);
    bad |= add_all(updates, "patches", ".lpatch", add_update);
    check_ways(updates);
    if (!bad) {
        const char *p = path("%s/index.json", dir);
        t = must(cJSON_Print(x));
        snprintf(comment, sizeof comment, "leptos-index %s %.0f", text_of(repo, "id"), serial);
        bad = write_file(p, t, strlen(t), 0644) || sign(p, app_key, comment);
        free(t);
        if (!bad && !signed_by(p, NULL, app_pub, NULL, 0))
            bad = say(p, "\"app_pub\" is not the public key of \"app_key\"");
        if (!bad)
            printf("%s: %d apps, %d system updates, serial %.0f, good for %.0f days\n", p, cJSON_GetArraySize(apps),
                   cJSON_GetArraySize(updates), serial, days);
    }
    if (bad)
        say(dir, "no index was made");
    cJSON_Delete(x);
    cJSON_Delete(repo);
    return bad;
}

/* DIR/app-key.new (or system-key.new): "leptos-key app ID NEWKEY", signed
   with the old key. Those who have the old one can take the new one. */
static int new_key(const char *what, const char *key, const char *pub)
{
    cJSON *repo;
    char line[64], text[300], comment[200], field[32], *t;
    int system = !strcmp(what, "system");
    if ((!system && strcmp(what, "app")) || read_repo(&repo))
        return system || !strcmp(what, "app") ? 1 : say(what, "\"app\" or \"system\"");
    if (!key_line(pub, line))
        return say(pub, "is no public key");
    if (!strcmp(line, app_pub) || !strcmp(line, system_pub))
        return say(pub, "is in use already");
    if (system && (!*system_key || !*system_pub))
        return say(dir, "repo.json needs the old \"system_key\" and \"system_pub\" for this");
    const char *p = path("%s/%s-key.new", dir, what);
    snprintf(text, sizeof text, "leptos-key %s %s %s\n", what, text_of(repo, "id"), line);
    snprintf(comment, sizeof comment, "leptos-key %s %s", what, text_of(repo, "id"));
    if (write_file(p, text, strlen(text), 0644) || sign(p, system ? system_key : app_key, comment))
        return 1;
    snprintf(field, sizeof field, "%s_key", what);
    cJSON_DeleteItemFromObjectCaseSensitive(repo, field);
    cJSON_AddStringToObject(repo, field, key);
    snprintf(field, sizeof field, "%s_pub", what);
    cJSON_DeleteItemFromObjectCaseSensitive(repo, field);
    cJSON_AddStringToObject(repo, field, pub);
    t = must(cJSON_Print(repo));
    int bad = write_file(path("%s/repo.json", dir), t, strlen(t), 0644);
    free(t);
    cJSON_Delete(repo);
    if (!bad)
        printf("%s: publish it with its .minisig, and leave them there. Sign the %s with the new key, then run "
               "mkrepo\n", p, system ? "patches" : "packs");
    return bad;
}

int main(int argc, char **argv)
{
    if (argc == 2 && argv[1][0] != '-') {
        dir = argv[1];
        return make_index();
    }
    if (argc == 6 && !strcmp(argv[1], "--new-key")) {
        dir = argv[5];
        return new_key(argv[2], argv[3], argv[4]);
    }
    fprintf(stderr, "usage: mkrepo DIR\n       mkrepo --new-key app|system NEW.key NEW.pub DIR\n");
    return 2;
}
