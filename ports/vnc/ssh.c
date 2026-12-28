/* ssh.c - see ssh.h. */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "ssh.h"

#define DROPBEAR "/apps/dropbear/bin/"

extern char **environ;

static void full_path(const char *path, char *out, size_t size)
{
    const char *home = getenv("HOME");
    if (strncmp(path, "~/", 2) == 0 && home) snprintf(out, size, "%s%s", home, path + 1);
    else snprintf(out, size, "%s", path);
}

int ssh_key_problem(const char *key, char *why, size_t size)
{
    char path[512], start[64];
    full_path(key, path, sizeof path);
    FILE *f = fopen(path, "r");
    size_t n = f ? fread(start, 1, sizeof start - 1, f) : 0;
    int e = errno;
    if (f) fclose(f);
    start[n] = '\0';
    if (!f && e == ENOENT)
        snprintf(why, size, "There is no key in %.200s. Make one in the Terminal:\n" DROPBEAR
                 "dropbearkey -t ed25519 -f %.200s\nand add the public key it prints to "
                 "~/.ssh/authorized_keys on the server.", key, key);
    else if (!f) snprintf(why, size, "%.200s: %s", key, strerror(e));
    else if (strncmp(start, "-----BEGIN", 10) == 0)
        snprintf(why, size, "%.200s is in OpenSSH's format. Dropbear needs its own; in the Terminal:\n" DROPBEAR
                 "dropbearconvert openssh dropbear %.200s " SSH_KEY, key, key);
    else if (strncmp(start, "ssh-", 4) == 0 || strncmp(start, "ecdsa-", 6) == 0)
        snprintf(why, size, "%.200s is a public key. Choose the private one, the file without .pub.", key);
    else if (n < 32) snprintf(why, size, "%.200s is not a key.", key);
    else return 0;
    memset(start, 0, sizeof start);
    return 1;
}

int ssh_start(struct ssh *s, const char *user, const char *host, int ssh_port,
              const char *key, int port, char *why, size_t size)
{
    int p[3][2] = { { -1, -1 }, { -1, -1 }, { -1, -1 } }, e = 0;
    char path[512], to[400], ssh_portstr[16], target[32];
    memset(s, 0, sizeof *s);
    s->in = s->out = s->err = -1;
    full_path(key, path, sizeof path);
    snprintf(to, sizeof to, "%s@%s", user, host);
    snprintf(ssh_portstr, sizeof ssh_portstr, "%d", ssh_port);
    snprintf(target, sizeof target, "127.0.0.1:%d", port);
    /* -q: the server's banner is not shown, so that all of stderr is
       dbclient's own words. -K: notice a dead network. -W: a picture is
       more than the 24 KiB on the way that is the default. */
    char *argv[] = { "dbclient", "-q", "-K", "15", "-W", "1048576",
                     "-o", "PasswordAuthentication=no", "-o", "DisableTrivialAuth=yes",
                     "-i", path, "-p", ssh_portstr, "-B", target, to, NULL };
    posix_spawn_file_actions_t files;
    posix_spawnattr_t attr;
    for (int i = 0; i < 3 && !e; i++) {
        if (pipe(p[i]) != 0) e = errno;
        else for (int k = 0; k < 2; k++) fcntl(p[i][k], F_SETFD, FD_CLOEXEC);
    }
    if (!e && (e = posix_spawn_file_actions_init(&files)) == 0) {
        if ((e = posix_spawnattr_init(&attr)) == 0) {
            /* A session of its own: no terminal to ask in, so it asks us. */
            e = posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSID);
            if (!e) e = posix_spawn_file_actions_adddup2(&files, p[0][0], 0);
            if (!e) e = posix_spawn_file_actions_adddup2(&files, p[1][1], 1);
            if (!e) e = posix_spawn_file_actions_adddup2(&files, p[2][1], 2);
            if (!e) e = posix_spawn(&s->pid, DROPBEAR "dbclient", &files, &attr, argv, environ);
            posix_spawnattr_destroy(&attr);
        }
        posix_spawn_file_actions_destroy(&files);
    }
    if (p[0][0] >= 0) close(p[0][0]);
    if (p[1][1] >= 0) close(p[1][1]);
    if (p[2][1] >= 0) close(p[2][1]);
    s->in = p[0][1];
    s->out = p[1][0];
    s->err = p[2][0];
    if (!e) return 0;
    s->pid = 0;
    ssh_close(s);
    if (e == ENOENT) snprintf(why, size, "SSH needs the Dropbear pack, which is not installed (dropbear.lapp).");
    else snprintf(why, size, "Cannot start SSH: %s", strerror(e));
    return -1;
}

/* What is there on stderr. 0: it is closed. */
static int listen_to(struct ssh *s)
{
    char more[256];
    int n = read(s->err, more, sizeof more);
    if (n <= 0) return n < 0 && errno == EINTR;
    if (s->nsaid + n >= sizeof s->said) {               /* the newest matters */
        size_t cut = s->nsaid + n + 1 - sizeof s->said;
        memmove(s->said, s->said + cut, s->nsaid - cut);
        s->nsaid -= cut;
    }
    memcpy(s->said + s->nsaid, more, n);
    s->nsaid += n;
    s->said[s->nsaid] = '\0';
    return 1;
}

enum ssh_news ssh_wait(struct ssh *s, int ms, char *key, size_t size)
{
    struct pollfd p[2] = { { s->out, POLLIN, 0 }, { s->err, POLLIN, 0 } };
    if (poll(p, s->err >= 0 ? 2 : 1, ms) <= 0) return SSH_NOTHING;
    if (s->err >= 0 && p[1].revents) {
        if (!listen_to(s)) { close(s->err); s->err = -1; }
        /* "(ssh-ed25519 fingerprint SHA256:...)", "... continue connecting? (y/n) " */
        char *ask = strstr(s->said, "(y/n)"), *from, *to;
        if (ask) {
            *ask = '\0';
            from = strrchr(s->said, '(');
            to = from ? strchr(from, ')') : NULL;
            if (to) *to = '\0';
            snprintf(key, size, "%s", to ? from + 1 : "?");
            s->nsaid = 0;
            s->said[0] = '\0';
            return SSH_QUESTION;
        }
    }
    if (!p[0].revents) return SSH_NOTHING;
    int n = read(s->out, s->first, sizeof s->first);
    if (n < 0 && errno == EINTR) return SSH_NOTHING;
    if (n <= 0) { s->ended = 1; return SSH_ENDED; }
    s->nfirst = n;
    return SSH_CONNECTED;
}

void ssh_answer(struct ssh *s, int yes)
{
    ssh_write(s, yes ? "y\n" : "n\n", 2);
}

int ssh_read(struct ssh *s, char *buf, size_t len)
{
    int n;
    if (s->nfirst) {
        if (len > s->nfirst) len = s->nfirst;
        memcpy(buf, s->first, len);
        s->nfirst -= len;
        memmove(s->first, s->first + len, s->nfirst);
        return len;
    }
    do n = read(s->out, buf, len); while (n < 0 && errno == EINTR);
    if (n <= 0) s->ended = 1;
    return n;
}

int ssh_write(struct ssh *s, const char *buf, size_t len)
{
    while (len) {
        int n = write(s->in, buf, len);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        buf += n;
        len -= n;
    }
    return 0;
}

int ssh_why(struct ssh *s, const char *user, const char *host, const char *key, char *why, size_t size)
{
    /* Its last words come with its end: stdout closes a little before. */
    for (int i = 0; i < 20 && s->ended && s->err >= 0; i++) {
        struct pollfd p = { s->err, POLLIN, 0 };
        if (poll(&p, 1, 100) > 0 && !listen_to(s)) break;
    }
    if (strstr(s->said, "host key mismatch"))
        snprintf(why, size, "%s has another SSH key than before. Somebody may be posing as it, or it was installed "
                 "again. If you know that its new key is right, delete its line in ~/.ssh/known_hosts.", host);
    else if (strstr(s->said, "No auth methods") || strstr(s->said, "Too many auth"))
        snprintf(why, size, "%s does not let %s in with the key %s. Its public half must be in "
                 "~/.ssh/authorized_keys there.", host, user, key);
    else {
        /* "Connection to jack@box:22 exited: ..." or "Exited: ..." */
        char *at = NULL, *next = s->said;
        while ((next = strstr(next, "xited: "))) at = next += 7;
        if (!at) return 0;
        at[strcspn(at, "\r\n")] = '\0';
        snprintf(why, size, "SSH: %s", at);
    }
    return 1;
}

void ssh_close(struct ssh *s)
{
    if (s->pid > 0) {
        kill(s->pid, SIGKILL);          /* (nothing of its own to tidy up) */
        while (waitpid(s->pid, NULL, 0) < 0 && errno == EINTR) { }
    }
    if (s->in >= 0) close(s->in);
    if (s->out >= 0) close(s->out);
    if (s->err >= 0) close(s->err);
    s->pid = 0;
    s->in = s->out = s->err = -1;
}
