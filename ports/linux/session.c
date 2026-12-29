/*
 * session.c: see session.h, and proto.h for what is said. Threads: one
 * reads what is typed, one writes what the guest sends (so that a slow
 * terminal holds up the session, and nothing else), one waits for signals.
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#include "guest.h"
#include "link.h"
#include "proto.h"
#include "session.h"

#define NUMBER 1

static char **command;
static int terminal, raw;
static struct termios saved;
static char trouble[300];
static int status = -1, started, over, asked;     /* asked: by which signal to end */

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static size_t credit = WINDOW;                  /* typed: the guest takes so much more */
static struct piece { struct piece *next; int to; uint32_t size; unsigned char data[]; } *first, **last = &first;

static void say(int type, const void *p, size_t n)
{
    unsigned char b[sizeof(struct frame) + FRAME_MAX];
    struct frame f = { NUMBER, (uint8_t)type, PROTO_VERSION, (uint32_t)n };
    memcpy(b, &f, sizeof f);
    if (n) memcpy(b + sizeof f, p, n);
    link_send(b, sizeof f + n);
}

static void restore(void) { if (raw) tcsetattr(0, TCSANOW, &saved); raw = 0; }

static struct open window(void)
{
    struct open o = { .terminal = (uint8_t)terminal };
    struct winsize w;
    if (terminal && ioctl(1, TIOCGWINSZ, &w) == 0) { o.columns = w.ws_col; o.rows = w.ws_row; }
    return o;
}

/* ---- Typed ----------------------------------------------------------------------------- */

static void *typed_thread(void *unused)
{
    static unsigned char b[FRAME_MAX];
    for (;;) {
        pthread_mutex_lock(&lock);
        while (!credit) pthread_cond_wait(&changed, &lock);
        size_t most = credit < sizeof b ? credit : sizeof b;
        pthread_mutex_unlock(&lock);
        ssize_t n = read(0, b, most);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        pthread_mutex_lock(&lock);
        credit -= (size_t)n;
        pthread_mutex_unlock(&lock);
        say(IN, b, (size_t)n);
    }
    if (terminal) say(SIGNAL, &(char){ SIGHUP }, 1);        /* the window is gone */
    else say(IN_END, NULL, 0);
    return unused;
}

/* ---- Written ----------------------------------------------------------------------------- */

static void *written_thread(void *unused)
{
    for (;;) {
        pthread_mutex_lock(&lock);
        while (!first && !over) pthread_cond_wait(&changed, &lock);
        struct piece *p = first;
        if (p && !(first = p->next)) last = &first;
        pthread_mutex_unlock(&lock);
        if (!p) break;                          /* all of it is out */
        for (uint32_t at = 0; at < p->size;) {
            ssize_t n = write(p->to, p->data + at, p->size - at);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) {                       /* nobody reads it any more */
                if (errno == EPIPE) say(SIGNAL, &(char){ SIGPIPE }, 1);
                break;
            }
            at += (uint32_t)n;
        }
        say(CREDIT, &p->size, sizeof p->size);
        free(p);
    }
    say(HALT, NULL, 0);
    return unused;
}

/* ---- Signals ------------------------------------------------------------------------------- */

static void *signal_thread(void *set)
{
    int s;
    while (sigwait(set, &s) == 0) {
        if (s == SIGWINCH) {
            struct open o = window();
            if (terminal) say(SIZE, &o, sizeof o);
            continue;
        }
        int again = asked;
        asked = s;
        if (again || !started) machine_kill();      /* it does not listen */
        char c = (char)(s == SIGINT ? 2 : s == SIGHUP ? 1 : 15);
        say(SIGNAL, &c, 1);
        if (s != SIGINT) say(HALT, NULL, 0);
    }
    return NULL;
}

/* ---- From the guest --------------------------------------------------------------------------- */

static void start(void)
{
    static const char *const pass[] = { "TERM", "LANG", "LC_ALL", "COLORTERM", "TZ" };
    char folder[1024] = "";                     /* the one we are in; from the desktop (/): home */
    size_t n = sizeof(struct open) + 2, at;
    if (!getcwd(folder, sizeof folder) || !strcmp(folder, "/")) *folder = 0;
    n += strlen(GUEST_FILES) + strlen(folder);
    for (size_t i = 0; i < sizeof pass / sizeof *pass; i++) if (getenv(pass[i])) n += strlen(pass[i]) + strlen(getenv(pass[i])) + 2;
    for (char **w = command; *w; w++) n += strlen(*w) + 1;
    char *b = malloc(sizeof(struct frame) + n);
    if (!b) return;
    struct open o = window();
    struct frame f = { NUMBER, OPEN, PROTO_VERSION, 0 };
    at = sizeof f;
    memcpy(b + at, &o, sizeof o);
    at += sizeof o;
    at += (size_t)sprintf(b + at, "%s%s", *folder ? GUEST_FILES : "", folder) + 1;
    for (size_t i = 0; i < sizeof pass / sizeof *pass; i++)
        if (getenv(pass[i])) at += (size_t)sprintf(b + at, "%s=%s", pass[i], getenv(pass[i])) + 1;
    b[at++] = 0;
    for (char **w = command; *w; w++) at += (size_t)sprintf(b + at, "%s", *w) + 1;
    f.size = (uint32_t)(at - sizeof f);
    memcpy(b, &f, sizeof f);
    link_send(b, at);
    free(b);
    if (terminal && tcgetattr(0, &saved) == 0) {
        struct termios t = saved;
        cfmakeraw(&t);
        raw = 1;
        atexit(restore);
        tcsetattr(0, TCSANOW, &t);
    }
    pthread_t t;
    started = 1;
    if (pthread_create(&t, NULL, typed_thread, NULL) != 0 || pthread_create(&t, NULL, written_thread, NULL) != 0) machine_kill();
}

static void heard(const struct frame *f, const unsigned char *p)
{
    switch (f->type) {
    case HELLO:
        if (f->version != PROTO_VERSION) machine_kill(); else if (!started) start();
        return;
    case TROUBLE:
        snprintf(trouble, sizeof trouble, "%.*s", (int)f->size, (const char *)p);
        return;
    }
    if (f->session != NUMBER) return;
    pthread_mutex_lock(&lock);
    if (f->type == OUT || f->type == ERR) {
        struct piece *n = malloc(sizeof *n + f->size);
        if (n) {
            *n = (struct piece){ NULL, f->type == OUT ? 1 : 2, f->size };
            memcpy(n->data, p, f->size);
            *last = n;
            last = &n->next;
        }
    } else if (f->type == EXIT && f->size == 1) {
        status = *p;
        over = 1;
    } else if (f->type == CREDIT && f->size == 4) {
        uint32_t n;
        memcpy(&n, p, 4);
        credit += n;
    }
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
}

void session_received(const void *from, size_t n)
{
    static unsigned char b[sizeof(struct frame) + FRAME_MAX];
    static size_t have;
    for (const unsigned char *p = from; n;) {
        struct frame f;
        size_t want = sizeof f;
        if (have >= sizeof f) {
            memcpy(&f, b, sizeof f);
            if (f.size > FRAME_MAX) { machine_kill(); return; }
            want += f.size;
        }
        size_t k = want - have < n ? want - have : n;
        memcpy(b + have, p, k);
        have += k;
        p += k;
        n -= k;
        if (have < sizeof f) return;
        memcpy(&f, b, sizeof f);
        if (f.size <= FRAME_MAX && have == sizeof f + f.size) { have = 0; heard(&f, b + sizeof f); }
    }
}

int session_prepare(char **words)
{
    static sigset_t set;
    pthread_t t;
    command = words;
    terminal = isatty(0) && isatty(1);
    signal(SIGPIPE, SIG_IGN);
    sigemptyset(&set);
    sigaddset(&set, SIGWINCH);
    sigaddset(&set, SIGTERM);
    sigaddset(&set, SIGHUP);
    sigaddset(&set, SIGINT);
    pthread_sigmask(SIG_BLOCK, &set, NULL);     /* (every thread made from now on, too) */
    return pthread_create(&t, NULL, signal_thread, &set) == 0 ? 0 : -1;
}

int session_status(void) { restore(); return status < 0 && asked ? 128 + asked : status; }
const char *session_trouble(void) { return trouble; }
