/*
 * host.c: see host.h. For each window there are two threads: one takes what
 * it says to the guest, the other what the guest says to it, so a slow
 * terminal holds up nobody else. When a window goes away before its command
 * has ended, the command gets a SIGHUP, and what it still writes is thrown
 * away here.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "guest.h"
#include "host.h"
#include "link.h"
#include "proto.h"

#define SLOTS 16                        /* windows, and commands whose window is gone */
#define STACK (64 * 1024)
#ifndef STAY
#define STAY  15                        /* seconds that Linux waits for the next window */
#endif

struct piece { struct piece *next; struct frame f; unsigned char data[]; };
struct window {
    int used, fd;
    uint16_t number;
    int gone, reader_done, opened;
    uint32_t owed;                      /* sent to the window, which has not said yet that it wrote it */
    struct piece *first, **last;
};
static struct window windows[SLOTS];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static int listener = -1, sockets, stopping, ready;
static char secret[65], run_path[1100], log_path[1100];

static int transfer(int fd, void *p, size_t n, int out)
{
    while (n) {
        ssize_t k = out ? send(fd, p, n, MSG_NOSIGNAL) : recv(fd, p, n, 0);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return -1;
        p = (char *)p + k;
        n -= (size_t)k;
    }
    return 0;
}

static void tell(uint16_t number, int type, const void *p, size_t n)
{
    unsigned char b[sizeof(struct frame) + 16];
    struct frame f = { number, (uint8_t)type, PROTO_VERSION, (uint32_t)n };
    memcpy(b, &f, sizeof f);
    if (n) memcpy(b + sizeof f, p, n);
    link_send(b, sizeof f + n);
}

static int start_thread(void *(*f)(void *), void *arg)
{
    pthread_t t;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, STACK);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    int e = pthread_create(&t, &a, f, arg);
    pthread_attr_destroy(&a);
    return e == 0 ? 0 : -1;
}

/* ---- The end of it all ---------------------------------------------------------------- */

static void *end_thread(void *unused)
{
    sleep(6);
    machine_kill();                     /* it does not listen */
    return unused;
}

static void stop(void)                  /* with the lock */
{
    if (stopping) return;
    stopping = 1;
    unlink(run_path);
    if (!ready || start_thread(end_thread, NULL) != 0) machine_kill();
    else tell(0, HALT, NULL, 0);
}

static void *signal_thread(void *set)
{
    int s;
    while (sigwait(set, &s) == 0) {
        pthread_mutex_lock(&lock);
        stop();
        pthread_mutex_unlock(&lock);
    }
    return NULL;
}

/* ---- A window ---------------------------------------------------------------------------- */

static void *to_window(void *arg)
{
    struct window *w = arg;
    int over = 0;
    pthread_mutex_lock(&lock);
    while (!over) {
        while (!w->first && !(w->gone && (w->fd >= 0 || !w->opened))) pthread_cond_wait(&changed, &lock);
        if (w->gone && w->fd >= 0) {
            while (!w->reader_done) pthread_cond_wait(&changed, &lock);
            close(w->fd);
            w->fd = -1;
            sockets--;
            pthread_cond_broadcast(&changed);
            if (w->owed) tell(w->number, CREDIT, &w->owed, 4);
            w->owed = 0;
            continue;
        }
        if (w->gone && !w->opened) break;       /* it never asked for anything */
        struct piece *p = w->first;
        if (!(w->first = p->next)) w->last = &w->first;
        int gone = w->gone, text = p->f.type == OUT || p->f.type == ERR;
        if (!gone && text) w->owed += p->f.size;
        pthread_mutex_unlock(&lock);
        if (!gone && transfer(w->fd, &p->f, sizeof p->f + p->f.size, 1) != 0) {
            shutdown(w->fd, SHUT_RDWR);
            gone = 1;
        }
        /* (The window gives credit itself, for what it has written.) */
        if (w->fd < 0 && text) tell(w->number, CREDIT, &p->f.size, 4);
        over = p->f.type == EXIT;
        free(p);
        pthread_mutex_lock(&lock);
        if (gone) w->gone = 1;
    }
    if (w->fd >= 0) {
        shutdown(w->fd, SHUT_WR);
        while (!w->reader_done) pthread_cond_wait(&changed, &lock);
        close(w->fd);
        sockets--;
    }
    while (w->first) { struct piece *p = w->first; w->first = p->next; free(p); }
    w->used = 0;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
    return NULL;
}

static int same(const char *a, const char *b, size_t n)     /* takes as long whether it is or not */
{
    unsigned char d = 0;
    while (n--) d |= (unsigned char)(*a++ ^ *b++);
    return d == 0;
}

static void from_window(struct window *w)
{
    unsigned char *b = malloc(sizeof(struct frame) + FRAME_MAX);
    struct frame f;
    struct knock k;
    struct timeval soon = { 3, 0 }, never = { 0, 0 };
    unsigned char version = PROTO_VERSION;
    setsockopt(w->fd, SOL_SOCKET, SO_RCVTIMEO, &soon, sizeof soon);
    if (!b || transfer(w->fd, &k, sizeof k, 0) != 0 || memcmp(k.magic, KNOCK, 8) || !same(k.secret, secret, 64) ||
        transfer(w->fd, &version, 1, 1) != 0) { free(b); return; }
    setsockopt(w->fd, SOL_SOCKET, SO_RCVTIMEO, &never, sizeof never);
    while (transfer(w->fd, &f, sizeof f, 0) == 0 && f.size <= FRAME_MAX && transfer(w->fd, b + sizeof f, f.size, 0) == 0) {
        if (f.type == HALT) {
            pthread_mutex_lock(&lock);
            stop();
            pthread_mutex_unlock(&lock);
            continue;
        }
        if (f.type != OPEN && f.type != IN && f.type != IN_END && f.type != SIZE && f.type != SIGNAL && f.type != CREDIT) break;
        if ((f.type == OPEN) == w->opened) break;           /* that first, and once */
        if (f.type == OPEN) {
            pthread_mutex_lock(&lock);
            w->opened = 1;
            pthread_mutex_unlock(&lock);
        }
        if (f.type == CREDIT) {
            uint32_t n;
            if (f.size != 4) break;
            memcpy(&n, b + sizeof f, 4);
            pthread_mutex_lock(&lock);
            int right = n <= w->owed;
            if (right) w->owed -= n;
            pthread_mutex_unlock(&lock);
            if (!right) break;
        }
        f.session = w->number;
        f.version = PROTO_VERSION;
        memcpy(b, &f, sizeof f);
        link_send(b, sizeof f + f.size);
    }
    free(b);
}

static void *window_thread(void *arg)
{
    struct window *w = arg;
    from_window(w);
    if (w->opened) {                    /* (for a command that has ended the guest does nothing) */
        tell(w->number, SIGNAL, &(char){ 1 }, 1);
        tell(w->number, IN_END, NULL, 0);
    }
    pthread_mutex_lock(&lock);
    w->gone = w->reader_done = 1;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
    return NULL;
}

int host_windows(void)
{
    pthread_mutex_lock(&lock);
    int n = sockets;
    pthread_mutex_unlock(&lock);
    return n;
}

static void *listen_thread(void *unused)
{
    static uint16_t number;
    int idle = 0;
    for (;;) {
        struct pollfd p = { listener, POLLIN, 0 };
        int n = poll(&p, 1, 1000);
        pthread_mutex_lock(&lock);
        idle = sockets || n > 0 ? 0 : idle + 1;
        if (idle > STAY) stop();
        if (stopping) {                 /* whoever comes now must wait for the next Linux */
            close(listener);
            pthread_mutex_unlock(&lock);
            return unused;
        }
        struct window *w = NULL;
        for (int i = 0; i < SLOTS && !w; i++) if (!windows[i].used) w = &windows[i];
        if (n <= 0 || !w || sockets == WINDOWS_MAX) {
            pthread_mutex_unlock(&lock);
            if (n > 0) usleep(100000);  /* it waits for another to end */
            continue;
        }
        pthread_mutex_unlock(&lock);
        int fd = accept(listener, NULL, NULL), one = 1;
        if (fd < 0) { usleep(100000); continue; }
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        pthread_mutex_lock(&lock);
        if (!++number) number = 1;
        *w = (struct window){ .used = 1, .fd = fd, .number = number, .last = &w->first };
        sockets++;
        if (start_thread(to_window, w) != 0) { close(fd); sockets--; w->used = 0; }
        else if (start_thread(window_thread, w) != 0) { w->gone = w->reader_done = 1; pthread_cond_broadcast(&changed); }
        pthread_mutex_unlock(&lock);
    }
}

/* ---- From the guest -------------------------------------------------------------------------- */

static void begin(void)                 /* Linux is up: open the door */
{
    struct sockaddr_in a;
    socklen_t l = sizeof a;
    unsigned char r[32];
    char temporary[1110], line[100];
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0 || bind(listener, (struct sockaddr *)&a, sizeof a) != 0 || listen(listener, 8) != 0 ||
        getsockname(listener, (struct sockaddr *)&a, &l) != 0 || getentropy(r, sizeof r) != 0) goto no;
    for (int i = 0; i < 32; i++) sprintf(secret + 2 * i, "%02x", r[i]);
    snprintf(temporary, sizeof temporary, "%s.new", run_path);
    unlink(temporary);
    int fd = open(temporary, O_WRONLY | O_CREAT | O_EXCL, 0600), n = sprintf(line, "%u %s\n", ntohs(a.sin_port), secret);
    if (fd < 0 || write(fd, line, (size_t)n) != n) goto no;
    close(fd);
    if (rename(temporary, run_path) != 0) goto no;
    /* From here on nobody reads what we say. */
    fflush(stderr);
    fd = open(log_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) fd = open("/dev/null", O_WRONLY);
    if (fd >= 0 && fd != 2) { dup2(fd, 2); close(fd); }
    pthread_mutex_lock(&lock);
    ready = 1;
    pthread_mutex_unlock(&lock);
    if (start_thread(listen_thread, NULL) == 0) return;
no:
    fprintf(stderr, "linux: its windows cannot reach it: %s\n", strerror(errno));
    machine_kill();
}

static void heard(const struct frame *f, const unsigned char *data)
{
    if (f->type == HELLO) { if (!ready) begin(); return; }
    if (f->type == TROUBLE) { fprintf(stderr, "linux: %.*s\n", (int)f->size, (const char *)data); return; }
    if (f->type != OUT && f->type != ERR && f->type != EXIT && f->type != CREDIT) return;
    pthread_mutex_lock(&lock);
    for (int i = 0; i < SLOTS; i++) {
        struct window *w = &windows[i];
        if (!w->used || w->number != f->session) continue;
        struct piece *p = malloc(sizeof *p + f->size);
        if (!p) { machine_kill(); break; }
        p->next = NULL;
        p->f = *f;
        memcpy(p->data, data, f->size);
        *w->last = p;
        w->last = &p->next;
        pthread_cond_broadcast(&changed);
    }
    pthread_mutex_unlock(&lock);
}

void host_received(const void *from, size_t n)
{
    static unsigned char b[sizeof(struct frame) + FRAME_MAX];
    static size_t have;
    for (const unsigned char *p = from; n;) {
        struct frame f;
        size_t want = sizeof f;
        if (have >= sizeof f) {
            memcpy(&f, b, sizeof f);
            want += f.size;
        }
        size_t k = want - have < n ? want - have : n;
        memcpy(b + have, p, k);
        have += k;
        p += k;
        n -= k;
        if (have < sizeof f) return;
        memcpy(&f, b, sizeof f);
        if (f.size > FRAME_MAX) { machine_kill(); return; }
        if (have == sizeof f + f.size) { have = 0; heard(&f, b + sizeof f); }
    }
}

static void *start_timer(void *unused)
{
    sleep(180);
    pthread_mutex_lock(&lock);
    if (!ready) {
        fprintf(stderr, "linux: Linux does not start\n");
        machine_kill();
    }
    pthread_mutex_unlock(&lock);
    return unused;
}

int host_prepare(const char *folder)
{
    static sigset_t set;
    snprintf(run_path, sizeof run_path, "%s/run", folder);
    snprintf(log_path, sizeof log_path, "%s/log", folder);
    unlink(run_path);                   /* one of a host that was killed */
    signal(SIGPIPE, SIG_IGN);
    sigemptyset(&set);
    sigaddset(&set, SIGTERM);
    sigaddset(&set, SIGHUP);
    sigaddset(&set, SIGINT);
    pthread_sigmask(SIG_BLOCK, &set, NULL);     /* (every thread made from now on, too) */
    return start_thread(signal_thread, &set) == 0 && start_thread(start_timer, NULL) == 0 ? 0 : -1;
}

int host_was_ready(void) { return ready; }

/* ---- In a window ----------------------------------------------------------------------------------- */

/* The file `name`, locked. -1: somebody else has it. -2: it cannot be opened. */
static int locked(const char *folder, const char *name, int make)
{
    char path[1100];
    snprintf(path, sizeof path, "%s/%s", folder, name);
    int fd = open(path, O_RDWR | make, 0600);
    if (fd < 0) return -2;
    struct flock whole = { .l_type = F_WRLCK, .l_whence = SEEK_SET };
    if (fcntl(fd, F_SETLK, &whole) == 0) return fd;
    close(fd);
    return -1;
}

int host_lock(const char *folder) { return locked(folder, "lock", O_CREAT); }

int host_runs(const char *folder)
{
    static const char *const names[] = { "disk", "lock" };
    for (int i = 0; i < 2; i++) {
        int fd = locked(folder, names[i], 0);
        if (fd == -1) return 1;
        if (fd >= 0) close(fd);         /* (that gives the lock back) */
    }
    return 0;
}

static int read_run(const char *folder, char *line, size_t size)
{
    char path[1100];
    snprintf(path, sizeof path, "%s/run", folder);
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    ssize_t n = read(fd, line, size - 1);
    close(fd);
    if (n <= 0) return -1;
    line[n] = 0;
    return 0;
}

int host_reach(const char *folder)
{
    char line[100], again[100];
    unsigned port;
    struct knock k;
    struct sockaddr_in a;
    unsigned char version;
    int one = 1;
    memcpy(k.magic, KNOCK, 8);
    if (read_run(folder, line, sizeof line) != 0 || sscanf(line, "%u %64c", &port, k.secret) != 2) return -1;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = htons((uint16_t)port);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    /* Is it the host, and not somebody who took the port after it was killed?
       It is, if it still runs now that we are connected. */
    if (connect(fd, (struct sockaddr *)&a, sizeof a) != 0 || !host_runs(folder) ||
        read_run(folder, again, sizeof again) != 0 || strcmp(line, again) ||
        transfer(fd, &k, sizeof k, 1) != 0 || transfer(fd, &version, 1, 0) != 0) { close(fd); return -1; }
    if (version != PROTO_VERSION) { close(fd); return -2; }
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    return fd;
}
