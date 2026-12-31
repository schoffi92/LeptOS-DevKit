/*
 * gitsrc.c - git sources: an app built from a branch or tag and installed
 * into /usr/local, as "make install" would. Everything here runs as the
 * user; root gets the finished files as one file (store.c, tree_pack).
 *
 * In ~/.cache/software/NAME: git (the repository), dest (DESTDIR of the
 * build), build.log.
 */
#include "scpt.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *repo_of(const struct source *s) { return cache("%s/git", s->name); }

int git_refresh(const struct source *s)
{
    char dir[512];
    snprintf(dir, sizeof dir, "%s", repo_of(s));
    setenv("GIT_TERMINAL_PROMPT", "0", 1);
    if (access(path("%s/.git/config", dir), F_OK) != 0) {
        if (remove_tree(dir) || make_dirs(dir, 0700))
            return 1;
        if (RUN(dir, -2, "git", "init", "-q") != 0 ||
            RUN(dir, -1, "git", "remote", "add", "origin", (char *)s->url) != 0)
            return say(s->name, "git cannot make its folder %s", dir);
    }
    /* Tags too, moved ones included: git_state sees that they moved. */
    if (RUN(dir, -1, "git", "fetch", "-q", "origin", "+refs/heads/*:refs/remotes/origin/*", "+refs/tags/*:refs/tags/*") != 0)
        return say(s->name, "git could not get what is new from %s", s->url);
    return 0;
}

/* The full name of the commit a ref means, or "". */
static void commit_of(const char *dir, const char *ref, char out[41])
{
    char *t = run_text(dir, 1 << 20, (char *const[]){ "git", "log", "-n", "1", (char *)ref, NULL });
    out[0] = '\0';
    if (t && !strncmp(t, "commit ", 7) && strspn(t + 7, "0123456789abcdef") == 40)
        snprintf(out, 41, "%.40s", t + 7);
    free(t);
}

/* How many commits a range has, or -1 (one of its ends is not there). */
static int count_range(const char *dir, const char *a, const char *b)
{
    char *t = run_text(dir, 1 << 24, (char *const[]){ "git", "log", "--oneline", (char *)path("%s..%s", a, b), NULL });
    int n = t ? 0 : -1;
    for (char *s = t; s && (s = strchr(s, '\n')); s++)
        n++;
    free(t);
    return n;
}

int git_state(const struct source *s, struct git_state *g)
{
    char dir[512], full[120];
    memset(g, 0, sizeof *g);
    snprintf(dir, sizeof dir, "%s", repo_of(s));
    if (access(path("%s/.git/config", dir), F_OK) != 0)
        return -say(s->name, "is not here yet (scpt refresh %s)", s->name);
    if (*s->tags) {
        char *t = run_text(dir, 1 << 22, (char *const[]){ "git", "tag", "-l", NULL });
        for (char *l = t ? strtok(t, "\r\n") : NULL; l; l = strtok(NULL, "\r\n"))
            if (strlen(l) < sizeof g->ref && !fnmatch(s->tags, l, 0) && (!*g->ref || version_cmp(l, g->ref) > 0))
                strcpy(g->ref, l);
        free(t);
        if (!*g->ref)
            return -say(s->name, "it has no tag like %s", s->tags);
    } else {
        snprintf(g->ref, sizeof g->ref, "%s", *s->tag ? s->tag : s->branch);
    }
    snprintf(full, sizeof full, "%s/%s", *s->branch ? "refs/remotes/origin" : "refs/tags", g->ref);
    commit_of(dir, full, g->commit);
    if (!*g->commit)
        return -say(s->name, "it has no %s %s", *s->branch ? "branch" : "tag", g->ref);
    const char *v = g->ref + (g->ref[0] == 'v' && g->ref[1] >= '0' && g->ref[1] <= '9');
    if (!*s->branch && plain_name(v) && strlen(v) < sizeof g->version)
        strcpy(g->version, v);
    else
        snprintf(g->version, sizeof g->version, "%.10s", g->commit);

    cJSON *r = installed_read(s->name);
    if (strcmp(text_of(r, "source"), s->name)) {
        cJSON_Delete(r);
        return 2;                       /* nothing installed from it */
    }
    char ref[100];
    int half = flag_of(r, "unfinished");
    snprintf(g->was, sizeof g->was, "%s", text_of(r, "commit"));
    snprintf(g->was_version, sizeof g->was_version, "%s", text_of(r, "version"));
    snprintf(ref, sizeof ref, "%s", text_of(r, "ref"));
    cJSON_Delete(r);
    if (!strcmp(g->was, g->commit))
        return half;
    if (*s->branch) {
        /* Followed only forwards: the installed commit has to be in it. */
        if (!strcmp(ref, g->ref) && count_range(dir, g->commit, g->was) != 0)
            snprintf(g->odd, sizeof g->odd, "the branch was rewritten: the installed commit is not in it any more");
    } else if (!strcmp(ref, g->ref)) {
        snprintf(g->odd, sizeof g->odd, "the tag %.60s was moved to another commit", ref);
    } else if (*s->tags && version_cmp(g->ref, ref) < 0) {
        return 0;                       /* the installed tag is gone; the rest is older */
    }
    int n = count_range(dir, g->was, g->commit);
    g->changes = n > 0 ? n : 0;
    return 1;
}

int git_log(const struct source *s, const struct git_state *g)
{
    const char *dir = repo_of(s);
    printf("%s %s, commit %.12s\n", *s->branch ? "Branch" : "Tag", g->ref, g->commit);
    if (*g->odd)
        printf("CAREFUL: %s.\n", g->odd);
    fflush(stdout);
    /* Through run_text: what the commits say goes to the screen without
       control characters. */
    char *t = run_text(dir, 1 << 24, (char *const[]){ "git", "log", "--oneline", "-n", "30",
                                                     (char *)(*g->was && !*g->odd ? path("%s..%s", g->was, g->commit) : g->commit), NULL });
    for (char *c = t; c && *c; c++)
        if ((unsigned char)*c < ' ' && *c != '\n')
            *c = ' ';
    if (t)
        fputs(t, stdout);
    free(t);
    return 0;
}

/* Signed with the key the source was added with? */
static int check_signed(const struct source *s, const struct git_state *g, const char *dir)
{
    char line[520], f[512];
    if (!*s->ssh_key)
        return 0;
    snprintf(line, sizeof line, "* %s\n", s->ssh_key);
    snprintf(f, sizeof f, "%s", cache("%s/signers", s->name));
    if (write_file(f, line, strlen(line), 0600) || RUN(dir, -2, "git", "config", "gpg.format", "ssh") != 0 ||
        RUN(dir, -2, "git", "config", "gpg.ssh.allowedSignersFile", f) != 0)
        return say(s->name, "git cannot be told the source's key");
    if (RUN(dir, -2, "git", "verify-commit", (char *)g->commit) == 0)
        return 0;
    if (!*s->branch && RUN(dir, -2, "git", "verify-tag", (char *)g->ref) == 0) {
        /* The tag as it is now is what was looked up before. */
        char now[41];
        commit_of(dir, path("refs/tags/%s", g->ref), now);
        if (!strcmp(now, g->commit))
            return 0;
    }
    return say(s->name, "%s %s is not signed with the source's SSH key: it is not built", *s->branch ? "the newest commit of"
               : "the tag", g->ref);
}

/* All but .git out of the repository, and the commit's files into it. */
static int check_out(const char *dir, const char *commit)
{
    DIR *d = opendir(dir);
    int bad = !d;
    char (*names)[256] = NULL;
    int n = 0;
    for (struct dirent *e; d && (e = readdir(d));)
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..") && strcmp(e->d_name, ".git")) {
            names = must(realloc(names, sizeof *names * (size_t)(n + 1)));
            snprintf(names[n++], sizeof *names, "%s", e->d_name);
        }
    if (d)
        closedir(d);
    for (int i = 0; i < n; i++)
        bad |= remove_tree(path("%s/%s", dir, names[i]));
    free(names);
    char now[41];
    if (!bad && RUN(dir, -1, "git", "reset", "-q", "--hard", (char *)commit) != 0)
        bad = 1;
    commit_of(dir, "HEAD", now);
    return bad || strcmp(now, commit) ? say(dir, "the commit cannot be checked out") : 0;
}

static void show_tail(const char *file)
{
    char *t = read_file(file, 1 << 26, NULL);
    if (!t)
        return;
    char *s = t + strlen(t);
    for (int lines = 0; s > t; s--)
        if (s[-1] == '\n' && lines++ == 25)
            break;
    fputs(s, stderr);
    free(t);
}

/* A pack the build left: its files, into dest. */
static int from_pack(const char *dir, const char *name, const char *dest)
{
    char pack[512];                     /* path()'s buffers are used again below */
    snprintf(pack, sizeof pack, "%s", path("%s/%s", dir, name));
    char *t = zip_entry(pack, "manifest.json", 1 << 20, NULL);
    cJSON *m = t ? cJSON_Parse(t) : NULL;
    const cJSON *f;
    int bad = !m && say(name, "is no pack that can be read");
    free(t);
    cJSON_ArrayForEach(f, cJSON_GetObjectItemCaseSensitive(m, "files")) {
        const char *p = text_of(f, "path");
        char to[512];
        size_t n;
        if (bad || !prefix_path(p)) {
            bad = say(p, "is no file an app may put in " PREFIX);
            break;
        }
        char *d = zip_entry(pack, p, 1u << 30, &n);
        snprintf(to, sizeof to, "%s", path("%s" PREFIX "/%s", dest, p));
        *strrchr(to, '/') = '\0';
        bad = (!d && say(p, "cannot be read from %s", name)) || make_dirs(to, 0755);
        to[strlen(to)] = '/';
        bad = bad || write_file(to, d, n, strtoul(text_of(f, "mode"), NULL, 8) & 0111 ? 0755 : 0644);
        free(d);
    }
    cJSON_Delete(m);
    return bad;
}

/* Where programs of installed packs are: LeptOS does not have them on PATH. */
static void add_path(const char *name)
{
    char dir[512];
    snprintf(dir, sizeof dir, "/apps/%s/bin", name);
    if (access(dir, F_OK) == 0) {
        const char *old = getenv("PATH");
        setenv("PATH", path("%s:%s", old ? old : "/bin", dir), 1);
    }
}

static int build(const struct source *s, const char *dir, const char *dest, const char *log)
{
    char *argv[40], *t = read_file(path("%s/leptos.json", dir), 65536, NULL);
    cJSON *j = t ? cJSON_Parse(t) : NULL;
    const cJSON *e;
    int n = 0, bad = 0;
    int out = open(log, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (out < 0)
        bad = say(log, "%s", strerror(errno));
    if (!bad && t && !j)
        bad = say(s->name, "its leptos.json is damaged");
    if (!bad && j && cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(j, "on_leptos")))
        bad = say(s->name, "does not build on LeptOS: %s", text_of(j, "why"));
    if (!bad && cJSON_GetObjectItemCaseSensitive(j, "source"))
        bad = say(s->name, "its leptos.json fetches its source from elsewhere: build it with the devkit command");
    setenv("DESTDIR", dest, 1);
    setenv("PREFIX", PREFIX, 1);
    add_path("make");
    cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(j, "needs"))
        if (cJSON_IsString(e) && plain_name(e->valuestring))
            add_path(e->valuestring);
    cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(j, "build"))
        if (cJSON_IsString(e) && n < 39)
            argv[n++] = e->valuestring;
    argv[n] = NULL;
    if (bad) {
        ;
    } else if (n) {
        bad = run(dir, out, argv) != 0;
        const char *pack = text_of(j, "pack");
        if (!bad && access(path("%s" PREFIX, dest), F_OK) != 0 && *pack)
            bad = !plain_path(pack) || from_pack(dir, pack, dest);
    } else {
        char d[540];
        snprintf(d, sizeof d, "DESTDIR=%s", dest);
        /* On the command line these win over what the Makefile says. */
        bad = RUN(dir, out, "make", "PREFIX=" PREFIX, "prefix=" PREFIX) != 0 ||
              RUN(dir, out, "make", "install", "PREFIX=" PREFIX, "prefix=" PREFIX, d) != 0;
    }
    if (out >= 0)
        close(out);
    cJSON_Delete(j);
    free(t);
    if (bad) {
        show_tail(log);
        return say(s->name, "it was not built, and nothing changed. The whole output: %s", log);
    }
    return 0;
}

/* Only PREFIX below DESTDIR? */
static int only_prefix(const char *dest)
{
    static const char *const step[] = { "", "/usr" }, *const next[] = { "usr", "local" };
    for (int i = 0; i < 2; i++) {
        DIR *d = opendir(path("%s%s", dest, step[i]));
        int odd = 0, there = 0;
        for (struct dirent *e; d && (e = readdir(d));) {
            if (!strcmp(e->d_name, next[i]))
                there = 1;
            else if (strcmp(e->d_name, ".") && strcmp(e->d_name, ".."))
                odd = say(e->d_name, "the app wants to put this outside of " PREFIX);
        }
        if (d)
            closedir(d);
        if (odd)
            return 0;
        if (!there)
            return !say(NULL, "the build installed no files into DESTDIR" PREFIX);
    }
    return 1;
}

int git_install(const struct source *s, int again)
{
    struct git_state g;
    struct items l = { 0 };
    char dir[512], dest[512], log[512], file[512], sha[65];
    if (!s->on)
        return say(s->name, "is switched off (scpt source on %s)", s->name);
    int st = git_state(s, &g);
    if (st < 0)
        return 1;
    if (st == 0 && !again) {
        printf("%s: the newest is installed already (--again builds it anew).\n", s->name);
        return 0;
    }
    if (*g.odd)
        return say(s->name, "%s. It is not followed. If you know why and trust it: scpt remove %s, then build it again",
                   g.odd, s->name);
    snprintf(dir, sizeof dir, "%s", repo_of(s));
    snprintf(dest, sizeof dest, "%s", cache("%s/dest", s->name));
    snprintf(log, sizeof log, "%s", cache("%s/build.log", s->name));
    snprintf(file, sizeof file, "%s", cache("%s/tree", s->name));
    if (check_signed(s, &g, dir))
        return 1;
    git_log(s, &g);
    if (!ask("Build it (as you, not as root)?"))
        return 1;
    if (remove_tree(dest) || make_dirs(dest, 0700) || check_out(dir, g.commit))
        return 1;
    printf("%s: building; the output goes to %s\n", s->name, log);
    int bad = build(s, dir, dest, log) || !only_prefix(dest) || tree_pack(path("%s" PREFIX, dest), file, &l) ||
              hash_file(file, sha) != 0;
    if (!bad) {
        printf("It installs %d files into " PREFIX ":\n", l.n);
        for (int i = 0; i < l.n && i < 40; i++)
            printf("  %s%s%s\n", l.v[i].path, l.v[i].link ? " -> " : "", l.v[i].link ? l.v[i].link : "");
        if (l.n > 40)
            printf("  ... and %d more\n", l.n - 40);
        bad = !ask("Install them?");
    }
    if (!bad && ROOT("tree", s->name, s->name, g.version, g.commit, g.ref, file, sha))
        bad = say(s->name, "not installed");
    items_free(&l);
    unlink(file);
    remove_tree(dest);
    return bad;
}
