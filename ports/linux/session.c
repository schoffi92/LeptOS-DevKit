/*
 * session.c: see session.h, and proto.h for what is said. Threads: this one
 * writes what the guest sends, one reads what is typed, one waits for signals.
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <termios.h>
#include <unistd.h>

#include "proto.h"
#include "session.h"

#define NUMBER 1

static char **command;
static int terminal, raw;
static struct termios saved;
static int host = -1, asked;                    /* asked: by which signal to end */

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static size_t credit = WINDOW;                  /* typed: the guest takes so much more */
static pthread_mutex_t sending = PTHREAD_MUTEX_INITIALIZER;

static int all(int fd, void *p, size_t n, int out)
{
    while (n) {
        ssize_t k = out ? write(fd, p, n) : read(fd, p, n);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return -1;
        p = (char *)p + k;
        n -= (size_t)k;
    }
    return 0;
}

static void say(int type, const void *p, size_t n)
{
    unsigned char b[sizeof(struct frame) + FRAME_MAX];
    struct frame f = { NUMBER, (uint8_t)type, PROTO_VERSION, (uint32_t)n };
    memcpy(b, &f, sizeof f);
    if (n) memcpy(b + sizeof f, p, n);
    pthread_mutex_lock(&sending);
    all(host, b, sizeof f + n, 1);
    pthread_mutex_unlock(&sending);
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

/* ---- Signals ------------------------------------------------------------------------------- */

static void *leave_thread(void *unused)
{
    sleep(2);                           /* (the host tells the command that we are gone) */
    exit(128 + asked);
    return unused;
}

static void *signal_thread(void *set)
{
    int s;
    pthread_t t;
    while (sigwait(set, &s) == 0) {
        if (s == SIGWINCH) {
            struct open o = window();
            if (terminal) say(SIZE, &o, sizeof o);
            continue;
        }
        if (asked) exit(128 + s);       /* it does not listen */
        asked = s;
        char c = (char)(s == SIGINT ? 2 : s == SIGHUP ? 1 : 15);
        say(SIGNAL, &c, 1);
        if (s != SIGINT) pthread_create(&t, NULL, leave_thread, NULL);
    }
    return NULL;
}

/* ---- To and from the guest --------------------------------------------------------------------------- */

static int start(void)
{
    static const char *const pass[] = { "TERM", "LANG", "LC_ALL", "COLORTERM", "TZ" };
    char folder[1024] = "";                     /* the one we are in; from the desktop (/): home */
    size_t n = sizeof(struct open) + 2, at;
    if (!getcwd(folder, sizeof folder) || !strcmp(folder, "/")) *folder = 0;
    n += strlen(GUEST_FILES) + strlen(folder);
    for (size_t i = 0; i < sizeof pass / sizeof *pass; i++) if (getenv(pass[i])) n += strlen(pass[i]) + strlen(getenv(pass[i])) + 2;
    for (char **w = command; *w; w++) n += strlen(*w) + 1;
    char *b = malloc(sizeof(struct frame) + n);
    if (!b) return -1;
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
    int e = all(host, b, at, 1);
    free(b);
    if (e) return -1;
    if (terminal && tcgetattr(0, &saved) == 0) {
        struct termios t = saved;
        cfmakeraw(&t);
        raw = 1;
        atexit(restore);
        tcsetattr(0, TCSANOW, &t);
    }
    return 0;
}

int session_run(int fd, char **words)
{
    static sigset_t set;
    static unsigned char b[FRAME_MAX];
    struct frame f;
    pthread_t t;
    host = fd;
    command = words;
    terminal = isatty(0) && isatty(1);
    signal(SIGPIPE, SIG_IGN);
    sigemptyset(&set);
    sigaddset(&set, SIGWINCH);
    sigaddset(&set, SIGTERM);
    sigaddset(&set, SIGHUP);
    sigaddset(&set, SIGINT);
    pthread_sigmask(SIG_BLOCK, &set, NULL);     /* (every thread made from now on, too) */
    if (start() != 0 || pthread_create(&t, NULL, typed_thread, NULL) != 0 || pthread_create(&t, NULL, signal_thread, &set) != 0) return -1;
    while (all(fd, &f, sizeof f, 0) == 0 && f.size <= FRAME_MAX && all(fd, b, f.size, 0) == 0) {
        if (f.type == EXIT && f.size == 1) {
            restore();
            return b[0];
        }
        if (f.type == CREDIT && f.size == 4) {
            uint32_t n;
            memcpy(&n, b, 4);
            pthread_mutex_lock(&lock);
            credit += n;
            pthread_cond_broadcast(&changed);
            pthread_mutex_unlock(&lock);
        }
        if (f.type != OUT && f.type != ERR) continue;
        if (all(f.type == OUT ? 1 : 2, b, f.size, 1) != 0 && errno == EPIPE)
            say(SIGNAL, &(char){ SIGPIPE }, 1);         /* nobody reads it any more */
        say(CREDIT, &f.size, sizeof f.size);
    }
    restore();
    return asked ? 128 + asked : -1;
}

void session_stop_linux(int fd) { host = fd; say(HALT, NULL, 0); }
