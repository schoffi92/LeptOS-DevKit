/*
 * init.c: the first program in the guest (/init of the pack's initrd,
 * statically linked). It mounts the disk, then runs what the host asks for
 * (../proto.h): shells on terminals of their own, commands on pipes. It
 * stays process 1 and buries whatever others leave behind.
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <net/route.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/signalfd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "../proto.h"

#define SESSIONS 32

static struct session {
    int used, terminal, ended, status;
    unsigned number;
    pid_t pid;
    int in, out[2];                     /* -1: closed. On a terminal in and out[0] are the same */
    unsigned char *typed;               /* WINDOW bytes: what the command has not read yet */
    size_t at, count;
    int in_end;
    size_t credit;                      /* the host takes so many bytes more */
} session[SESSIONS];
static int host = -1;                   /* the port */

/* ---- To the host ---------------------------------------------------------------- */

static void send_all(const void *p, size_t n)
{
    for (const char *c = p; n;) {
        ssize_t k = write(host, c, n);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) { sleep(1); continue; }     /* nobody to tell */
        c += k;
        n -= (size_t)k;
    }
}

static void say(unsigned number, int type, const void *p, size_t n)
{
    static unsigned char b[sizeof(struct frame) + FRAME_MAX];
    struct frame f = { (uint16_t)number, (uint8_t)type, PROTO_VERSION, (uint32_t)n };
    memcpy(b, &f, sizeof f);
    if (n) memcpy(b + sizeof f, p, n);
    send_all(b, sizeof f + n);
}

/* ---- The end --------------------------------------------------------------------- */

static void stop(void)
{
    sync();
    reboot(RB_AUTOBOOT);                /* the host takes a restart as the end */
    for (;;) pause();
}

static void trouble(const char *what)
{
    char b[300];
    int n = snprintf(b, sizeof b, "%s: %s", what, strerror(errno));
    fprintf(stderr, "init: %s\n", b);
    if (host >= 0) { say(0, TROUBLE, b, (size_t)n); usleep(300000); }
    stop();
}

static void halt(void)
{
    for (int i = 0; i < SESSIONS; i++) if (session[i].used) kill(-session[i].pid, SIGHUP);
    kill(-1, SIGCONT);
    kill(-1, SIGTERM);
    for (int i = 0; i < 100; i++) {
        while (waitpid(-1, NULL, WNOHANG) > 0) ;
        if (kill(-1, 0) != 0 && errno == ESRCH) break;
        if (i == 80) kill(-1, SIGKILL);
        usleep(20000);
    }
    sync();
    mount(NULL, "/", NULL, MS_REMOUNT | MS_RDONLY, NULL);
    stop();
}

/* ---- Sessions ---------------------------------------------------------------------- */

static void close_fd(int *fd) { if (*fd >= 0) close(*fd); *fd = -1; }

static void set_size(int fd, const struct open *o)
{
    struct winsize w = { .ws_row = o->rows, .ws_col = o->columns };
    if (w.ws_row && w.ws_col) ioctl(fd, TIOCSWINSZ, &w);
}

/* The child: never returns. */
static void run(int terminal, char **words, char **env, const char *folder)
{
    static char *shell_words[2], login[64];
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, NULL);
    signal(SIGPIPE, SIG_DFL);
    setsid();
    if (terminal) ioctl(0, TIOCSCTTY, 0);
    struct passwd *u = getpwuid(0);
    const char *home = u && *u->pw_dir ? u->pw_dir : "/", *shell = u && *u->pw_shell ? u->pw_shell : "/bin/sh";
    clearenv();
    setenv("PATH", "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin", 1);
    setenv("HOME", home, 1);
    setenv("USER", "root", 1);
    setenv("LOGNAME", "root", 1);
    setenv("SHELL", shell, 1);
    for (; *env; env++) putenv(*env);
    if (!*folder || chdir(folder) != 0)
        if (chdir(home) != 0 && chdir("/") != 0) _exit(126);
    if (*words) {
        execvp(words[0], words);
        fprintf(stderr, "linux: %s: %s\n", words[0], errno == ENOENT ? "not found" : strerror(errno));
        _exit(errno == ENOENT ? 127 : 126);
    }
    const char *base = strrchr(shell, '/') ? strrchr(shell, '/') + 1 : shell;
    snprintf(login, sizeof login, "-%s", base);
    shell_words[0] = login;
    execv(shell, shell_words);
    execl("/bin/sh", "-sh", (char *)NULL);
    fprintf(stderr, "linux: no shell: %s\n", strerror(errno));
    _exit(127);
}

static void refuse(unsigned number, const char *why)
{
    unsigned char status = 126;
    say(number, ERR, why, strlen(why));
    say(number, EXIT, &status, 1);
}

static struct session *find(unsigned number)
{
    for (int i = 0; i < SESSIONS; i++) if (session[i].used && session[i].number == number) return &session[i];
    return NULL;
}

static void open_session(unsigned number, char *p, size_t size)
{
    struct open o;
    char *strings[1024], *folder;
    int n = 0, gap = -1;
    struct session *s = NULL;
    for (int i = 0; i < SESSIONS && !s; i++) if (!session[i].used) s = &session[i];
    if (!s) { refuse(number, "linux: too many at once\n"); return; }
    if (size < sizeof o + 2 || p[size - 1]) return;
    memcpy(&o, p, sizeof o);
    p += sizeof o;
    size -= sizeof o;
    folder = p;
    p += strlen(p) + 1;
    for (char *end = folder + size; p < end && n < 1022; p += strlen(p) + 1) {
        if (gap < 0 && !*p) { gap = n; strings[n++] = NULL; }
        else strings[n++] = p;
    }
    if (gap < 0) return;
    strings[n] = NULL;

    int in[2] = { -1, -1 }, out[2] = { -1, -1 }, err[2] = { -1, -1 };
    if (o.terminal) {
        in[1] = open("/dev/ptmx", O_RDWR | O_NOCTTY | O_CLOEXEC);
        int zero = 0, pts;
        char name[32];
        if (in[1] < 0 || ioctl(in[1], TIOCSPTLCK, &zero) != 0 || ioctl(in[1], TIOCGPTN, &pts) != 0) goto no;
        snprintf(name, sizeof name, "/dev/pts/%d", pts);
        in[0] = open(name, O_RDWR | O_NOCTTY | O_CLOEXEC);
        if (in[0] < 0) goto no;
        set_size(in[1], &o);
    } else if (pipe2(in, O_CLOEXEC) != 0 || pipe2(out, O_CLOEXEC) != 0 || pipe2(err, O_CLOEXEC) != 0) goto no;

    unsigned char *typed = malloc(WINDOW);
    pid_t pid = typed ? fork() : -1;
    if (pid < 0) { free(typed); goto no; }
    if (pid == 0) {
        dup2(in[0], 0);
        dup2(o.terminal ? in[0] : out[1], 1);
        dup2(o.terminal ? in[0] : err[1], 2);
        run(o.terminal, strings + gap + 1, strings, folder);
    }
    close(in[0]);
    close_fd(&out[1]);
    close_fd(&err[1]);
    *s = (struct session){ .used = 1, .terminal = o.terminal, .number = number, .pid = pid, .in = in[1],
                           .out = { o.terminal ? in[1] : out[0], err[0] }, .typed = typed, .credit = WINDOW };
    fcntl(s->in, F_SETFL, O_NONBLOCK);
    if (!o.terminal) {
        fcntl(s->out[0], F_SETFL, O_NONBLOCK);
        fcntl(s->out[1], F_SETFL, O_NONBLOCK);
    }
    return;
no:
    for (int i = 0; i < 2; i++) { close_fd(&in[i]); close_fd(&out[i]); close_fd(&err[i]); }
    refuse(number, "linux: cannot start it\n");
}

static void close_in(struct session *s)
{
    if (s->in < 0) return;
    if (s->terminal) return;            /* (one descriptor for both ways) */
    close_fd(&s->in);
}

static void pass_in(struct session *s)  /* what was typed, to the command */
{
    uint32_t did = 0;
    while (s->in >= 0 && s->count) {
        ssize_t n = write(s->in, s->typed + s->at, s->count);
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) break;
        if (n < 0) n = (ssize_t)s->count;       /* nobody reads it: it is gone */
        did += (uint32_t)n;
        s->at += (size_t)n;
        s->count -= (size_t)n;
    }
    if (did) say(s->number, CREDIT, &did, sizeof did);
    if (!s->count) {
        s->at = 0;
        if (s->in_end) close_in(s);
    }
}

/* What the command has written. 1: something came. */
static int pass_out(struct session *s, int which)
{
    static unsigned char b[FRAME_MAX];
    size_t most = s->credit < sizeof b ? s->credit : sizeof b;
    if (s->out[which] < 0 || !most) return 0;
    ssize_t n = read(s->out[which], b, most);
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) return 0;
    if (n <= 0) {
        if (which == 0 && s->terminal) s->in = -1;
        close_fd(&s->out[which]);
        return 0;
    }
    s->credit -= (size_t)n;
    say(s->number, which ? ERR : OUT, b, (size_t)n);
    return 1;
}

static void finish(struct session *s)   /* the command has ended: the rest of its words, then that */
{
    if (!s->ended) return;
    while (pass_out(s, 0) || pass_out(s, 1)) ;
    if (!s->credit) return;             /* later */
    unsigned char status = (unsigned char)s->status;
    say(s->number, EXIT, &status, 1);
    if (s->terminal) s->in = -1;
    close_fd(&s->in);
    close_fd(&s->out[0]);
    close_fd(&s->out[1]);
    free(s->typed);
    s->used = 0;
}

static void bury(void)
{
    int w;
    pid_t p;
    while ((p = waitpid(-1, &w, WNOHANG)) > 0)
        for (int i = 0; i < SESSIONS; i++)
            if (session[i].used && session[i].pid == p) {
                session[i].ended = 1;
                session[i].status = WIFEXITED(w) ? WEXITSTATUS(w) : 128 + WTERMSIG(w);
            }
}

static void heard(const struct frame *f, char *p)
{
    struct session *s = find(f->session);
    switch (f->type) {
    case OPEN: if (!s) open_session(f->session, p, f->size); return;
    case HALT: halt(); return;
    }
    if (!s) return;
    switch (f->type) {
    case IN:
        if (s->count + f->size > WINDOW) return;                /* (more than it was allowed) */
        if (s->at + s->count + f->size > WINDOW) {
            memmove(s->typed, s->typed + s->at, s->count);
            s->at = 0;
        }
        memcpy(s->typed + s->at + s->count, p, f->size);
        s->count += f->size;
        pass_in(s);
        return;
    case IN_END:
        s->in_end = 1;
        pass_in(s);
        return;
    case SIZE:
        if (s->terminal && s->in >= 0 && f->size == sizeof(struct open)) set_size(s->in, (struct open *)p);
        return;
    case SIGNAL: if (f->size == 1 && p[0] > 0) kill(-s->pid, p[0]); return;
    case CREDIT:
        if (f->size == 4) { uint32_t n; memcpy(&n, p, 4); s->credit += n; }
        return;
    }
}

/* ---- Starting ------------------------------------------------------------------------- */

static void mounted(const char *what, const char *where, const char *type, unsigned long flags, const char *options)
{
    mkdir(where, 0755);
    mount(what, where, type, flags, options);
}

static void open_host(void)
{
    char path[300];
    for (int tries = 0; tries < 200; tries++) {
        DIR *d = opendir("/sys/class/virtio-ports");
        struct dirent *e;
        while (d && (e = readdir(d))) {
            if (e->d_name[0] == '.') continue;
            snprintf(path, sizeof path, "/dev/%s", e->d_name);
            if ((host = open(path, O_RDWR | O_CLOEXEC)) >= 0) break;
        }
        if (d) closedir(d);
        if (host >= 0) return;
        usleep(20000);
    }
    trouble("no way to the host");
}

/* The cable that ../net.c holds the other end of. */
static void network(void)
{
    int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    struct ifreq r = { .ifr_name = "lo", .ifr_flags = IFF_UP };
    struct sockaddr_in a = { .sin_family = AF_INET };
    ioctl(s, SIOCSIFFLAGS, &r);
    strcpy(r.ifr_name, "eth0");
    a.sin_addr.s_addr = inet_addr("100.115.92.2");
    memcpy(&r.ifr_addr, &a, sizeof a);
    if (ioctl(s, SIOCSIFADDR, &r) == 0) {
        a.sin_addr.s_addr = inet_addr("255.255.255.0");
        memcpy(&r.ifr_netmask, &a, sizeof a);
        ioctl(s, SIOCSIFNETMASK, &r);
        r.ifr_flags = IFF_UP;
        ioctl(s, SIOCSIFFLAGS, &r);
        struct rtentry way = { .rt_flags = RTF_UP | RTF_GATEWAY };
        a.sin_addr.s_addr = inet_addr("100.115.92.1");
        memcpy(&way.rt_gateway, &a, sizeof a);
        a.sin_addr.s_addr = 0;
        memcpy(&way.rt_dst, &a, sizeof a);
        memcpy(&way.rt_genmask, &a, sizeof a);
        ioctl(s, SIOCADDRT, &way);
    }
    close(s);
}

int main(void)
{
    static char buffer[sizeof(struct frame) + 2 * FRAME_MAX + 65536];
    size_t have = 0;
    sigset_t child;
    signal(SIGPIPE, SIG_IGN);
    mounted("dev", "/dev", "devtmpfs", MS_NOSUID, NULL);
    mounted("sys", "/sys", "sysfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
    open_host();

    mkdir("/disk", 0755);
    if (mount("/dev/vda", "/disk", "ext4", MS_NOATIME, "discard") != 0) trouble("cannot use the disk");
    chdir("/disk");
    mounted("dev", "/disk/dev", "devtmpfs", MS_NOSUID, NULL);
    mounted("proc", "/disk/proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
    mounted("sys", "/disk/sys", "sysfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
    if (mount("/disk", "/", NULL, MS_MOVE, NULL) != 0 || chroot(".") != 0 || chdir("/") != 0) trouble("cannot use the disk");
    mounted("devpts", "/dev/pts", "devpts", MS_NOSUID | MS_NOEXEC, "mode=620,gid=5,ptmxmode=666");
    mounted("shm", "/dev/shm", "tmpfs", MS_NOSUID | MS_NODEV, "mode=1777");
    mounted("run", "/run", "tmpfs", MS_NOSUID | MS_NODEV, "mode=755");
    mounted("cgroup", "/sys/fs/cgroup", "cgroup2", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
    mkdir("/mnt", 0755);
    /* Nothing is kept of it here: LeptOS's programs change those files too. */
    mounted(FILES_TAG, GUEST_FILES, "9p", MS_NOSUID | MS_NODEV,
            "trans=virtio,version=9p2000.L,msize=65536,cache=none,access=any,noxattr");
    symlink("/proc/self/fd", "/dev/fd");
    symlink("/proc/self/fd/0", "/dev/stdin");
    symlink("/proc/self/fd/1", "/dev/stdout");
    symlink("/proc/self/fd/2", "/dev/stderr");

    char name[65] = "linux";
    FILE *f = fopen("/etc/hostname", "r");
    if (f) {
        if (fgets(name, sizeof name, f)) name[strcspn(name, " \r\n")] = 0;
        fclose(f);
    }
    if (*name) sethostname(name, strlen(name));

    network();

    sigemptyset(&child);
    sigaddset(&child, SIGCHLD);
    sigprocmask(SIG_BLOCK, &child, NULL);
    int dead = signalfd(-1, &child, SFD_CLOEXEC | SFD_NONBLOCK);
    fcntl(host, F_SETFL, 0);
    say(0, HELLO, NULL, 0);

    for (;;) {
        struct pollfd p[2 + 3 * SESSIONS];
        struct session *whose[2 + 3 * SESSIONS];
        int kind[2 + 3 * SESSIONS], n = 2;
        p[0] = (struct pollfd){ host, POLLIN, 0 };
        p[1] = (struct pollfd){ dead, POLLIN, 0 };
        for (int i = 0; i < SESSIONS; i++) {
            struct session *s = &session[i];
            if (!s->used) continue;
            for (int k = 0; k < 3; k++) {
                int fd = k == 2 ? s->in : s->out[k];
                if (fd < 0 || (k == 2 ? !s->count : !s->credit)) continue;
                p[n] = (struct pollfd){ fd, k == 2 ? POLLOUT : POLLIN, 0 };
                whose[n] = s;
                kind[n++] = k;
            }
        }
        if (poll(p, (nfds_t)n, -1) < 0) continue;
        for (int i = 2; i < n; i++) {
            if (!p[i].revents || !whose[i]->used) continue;
            if (kind[i] == 2) pass_in(whose[i]); else pass_out(whose[i], kind[i]);
        }
        if (p[1].revents) {
            struct signalfd_siginfo info;
            while (read(dead, &info, sizeof info) > 0) ;
            bury();
        }
        if (p[0].revents & POLLIN) {
            ssize_t k = read(host, buffer + have, sizeof buffer - have);
            if (k > 0) have += (size_t)k;
            size_t at = 0;
            struct frame h;
            while (have - at >= sizeof h) {
                memcpy(&h, buffer + at, sizeof h);
                if (h.size > sizeof buffer - sizeof h - 1) halt();              /* out of step: nothing can be trusted */
                if (have - at < sizeof h + h.size) break;
                heard(&h, buffer + at + sizeof h);
                at += sizeof h + h.size;
            }
            memmove(buffer, buffer + at, have - at);
            have -= at;
        } else if (p[0].revents) usleep(50000);
        for (int i = 0; i < SESSIONS; i++) if (session[i].used) finish(&session[i]);
    }
}
