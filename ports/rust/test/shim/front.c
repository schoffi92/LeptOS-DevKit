/* front.c - the half of the test shim a program for LeptOS sees: compiled with
 * LeptOS's own headers, so types, sizes and numbers are LeptOS's. back.c does
 * the work on Linux. A function that is not here is the same on both (malloc,
 * getcwd, send, ...): the program then gets glibc's. */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <pthread.h>
#include <pwd.h>
#include <signal.h>
#include <termios.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>
#include "names.h"

#define X(n) n,
const int l_errnos[] = {ERRNOS 0}, l_signals[] = {SIGNALS 0}, l_oflags[] = {OFLAGS 0},
    l_sysconfs[] = {SYSCONFS 0}, l_maps[] = {MAPS 0}, l_fcntls[] = {FCNTLS 0},
    l_ioctls[] = {IOCTLS 0};
#undef X
#define COUNT(a) (int)(sizeof(a) / sizeof(a[0]) - 1)

static int number(const int *from, const int *to, int n, int v, const char *what)
{
    for (int i = 0; i < n; i++)
        if (from[i] == v) return to[i];
    if (what) h_fatal(what);
    return -1;
}
static int flags(const int *from, const int *to, int n, int v, const char *what)
{
    int r = 0;
    for (int i = 0; i < n; i++)
        if (v & from[i]) r |= to[i], v &= ~from[i];
    if (v) h_fatal(what);
    return r;
}

/* errno: Linux's, as LeptOS's number, when the program looks. */
static _Thread_local int my_errno;
int *__errno(void)
{
    int *h = h_errno_p();
    if (*h) {
        int e = number(h_errnos, l_errnos, COUNT(l_errnos), *h, NULL);
        my_errno = e == -1 ? EIO : e;
        *h = 0;
    }
    return &my_errno;
}
int __xpg_strerror_r(int e, char *buf, size_t n)
{
    int h = number(l_errnos, h_errnos, COUNT(l_errnos), e, NULL);
    return h_strerror(h == -1 ? 9999 : h, buf, n);
}

/* files */
int open(const char *path, int fl, ...)
{
    va_list a;
    va_start(a, fl);
    int mode = fl & O_CREAT ? va_arg(a, int) : 0;
    va_end(a);
    return h_open(path, flags(l_oflags, h_oflags, COUNT(l_oflags), fl, "open: flags"), mode);
}
static int dostat(int how, int fd, const char *path, struct stat *st)
{
    struct nstat n;
    if (h_stat(how, fd, path, &n)) return -1;
    memset(st, 0, sizeof *st);
    st->st_dev = n.dev; st->st_ino = n.ino; st->st_mode = n.mode; st->st_nlink = n.nlink;
    st->st_uid = n.uid; st->st_gid = n.gid; st->st_rdev = n.rdev; st->st_size = n.size;
    st->st_blksize = n.blksize; st->st_blocks = n.blocks;
    st->st_atim = (struct timespec){n.t[0], n.t[1]};
    st->st_mtim = (struct timespec){n.t[2], n.t[3]};
    st->st_ctim = (struct timespec){n.t[4], n.t[5]};
    return 0;
}
int stat(const char *p, struct stat *st) { return dostat(0, -1, p, st); }
int lstat(const char *p, struct stat *st) { return dostat(1, -1, p, st); }
int fstat(int fd, struct stat *st) { return dostat(2, fd, NULL, st); }
int chown(const char *p, uid_t u, gid_t g)
{
    return h_chown(p, u == (uid_t)-1 ? -1 : u, g == (gid_t)-1 ? -1 : g, 0);
}
int lchown(const char *p, uid_t u, gid_t g)
{
    return h_chown(p, u == (uid_t)-1 ? -1 : u, g == (gid_t)-1 ? -1 : g, 1);
}
int fcntl(int fd, int cmd, ...)
{
    va_list a;
    va_start(a, cmd);
    long arg = va_arg(a, long);
    va_end(a);
    int h = number(l_fcntls, h_fcntls, COUNT(l_fcntls), cmd, "fcntl: command");
    if (cmd == F_SETFL)
        arg = flags(l_oflags, h_oflags, COUNT(l_oflags), (int)arg, "fcntl: flags");
    long r = h_fcntl(fd, h, arg);
    if (cmd == F_GETFL && r >= 0) {
        int v = 0;
        for (int i = 0; i < COUNT(l_oflags); i++)
            if ((r & h_oflags[i]) == h_oflags[i]) v |= l_oflags[i];
        r = v;
    }
    return r;
}
int ioctl(int fd, unsigned long cmd, ...)
{
    va_list a;
    va_start(a, cmd);
    void *arg = va_arg(a, void *);
    va_end(a);
    return h_ioctl(fd, number(l_ioctls, h_ioctls, COUNT(l_ioctls), (int)cmd, "ioctl"), arg);
}
/* As LeptOS: mmap gives no executable memory, and none is ever writable and
   executable at once. */
int mprotect(void *p, size_t n, int prot)
{
    if ((prot & PROT_WRITE) && (prot & PROT_EXEC)) { errno = EACCES; return -1; }
    return h_mprotect(p, n, prot);
}
void *mmap(void *p, size_t n, int prot, int fl, int fd, off_t off)
{
    if (prot & PROT_EXEC) { errno = EACCES; return MAP_FAILED; }
    return h_mmap(p, n, prot, flags(l_maps, h_maps, COUNT(l_maps), fl, "mmap: flags"), fd, off);
}

/* The program names no version of it, and glibc's oldest takes no NULL. */
char *realpath(const char *p, char *b) { return h_realpath(p, b); }

static void times(const struct timespec t[2], long v[4])
{
    for (int i = 0; i < 2; i++) {
        long n = t[i].tv_nsec;              /* UTIME_NOW -2, UTIME_OMIT -1; Linux's: */
        v[2 * i] = t[i].tv_sec;
        v[2 * i + 1] = n == -2 ? (1l << 30) - 1 : n == -1 ? (1l << 30) - 2 : 0; /* whole seconds */
    }
}
int futimens(int fd, const struct timespec t[2])
{
    long v[4];
    times(t, v);
    return h_utimens(fd, NULL, v, 0);
}
int utimensat(int dir, const char *path, const struct timespec t[2], int fl)
{
    long v[4];
    if (dir != AT_FDCWD) h_fatal("utimensat: folder");
    times(t, v);
    return h_utimens(-1, path, v, fl == AT_SYMLINK_NOFOLLOW);
}

struct __rat_dir { int fd, pos, len; struct dirent d; char buf[4096]; };
DIR *opendir(const char *path)
{
    int fd = h_opendir(path);
    if (fd < 0) return NULL;
    DIR *d = calloc(1, sizeof *d);
    d->fd = fd;
    return d;
}
struct dirent *readdir(DIR *d)
{
    unsigned long ino;
    int isdir;
    if (!h_nextdir(d->fd, d->buf, &d->pos, &d->len, &ino, &isdir, d->d.d_name)) return NULL;
    d->d.d_ino = ino;
    d->d.d_type = isdir ? DT_DIR : DT_REG;  /* all LeptOS tells: a link is DT_REG */
    return &d->d;
}
int closedir(DIR *d) { h_close(d->fd); free(d); return 0; }

/* users and groups: numbers of 16 bits */
static int user(const char *name, uid_t uid, struct passwd *p, char *b, size_t n, struct passwd **r)
{
    struct nuser u;
    int e = h_user(name, uid, b, n, &u);
    *r = NULL;
    if (e) return e == -1 ? 0 : number(h_errnos, l_errnos, COUNT(l_errnos), e, "getpw: error");
    *p = (struct passwd){.pw_name = u.name, .pw_passwd = u.passwd, .pw_uid = u.uid, .pw_gid = u.gid,
                         .pw_comment = "", .pw_gecos = u.gecos, .pw_dir = u.dir, .pw_shell = u.shell};
    *r = p;
    return 0;
}
int getpwnam_r(const char *s, struct passwd *p, char *b, size_t n, struct passwd **r) { return user(s, 0, p, b, n, r); }
int getpwuid_r(uid_t i, struct passwd *p, char *b, size_t n, struct passwd **r) { return user(NULL, i, p, b, n, r); }
struct group *getgrnam(const char *name)
{
    static struct group g;
    static char *none[1];
    struct nuser u;
    if (h_group(name, &u)) return NULL;
    g = (struct group){.gr_name = u.name, .gr_passwd = u.passwd, .gr_gid = u.gid, .gr_mem = none};
    return &g;
}

/* time, the system */
int clock_gettime(clockid_t c, struct timespec *t)
{
    if (c != CLOCK_REALTIME && c != CLOCK_MONOTONIC) h_fatal("clock_gettime: clock");
    long v[2];
    h_now(c == CLOCK_MONOTONIC, v);
    t->tv_sec = v[0]; t->tv_nsec = v[1];
    return 0;
}
long sysconf(int name)
{
    int h = number(l_sysconfs, h_sysconfs, COUNT(l_sysconfs), name, NULL);
    if (h == -1) { errno = EINVAL; return -1; }
    return h_sysconf(h);
}
int uname(struct utsname *u)
{
    return h_uname(u->sysname, u->nodename, u->release, u->version, u->machine, sizeof u->nodename);
}

/* processes, signals */
static int hsig(int s) { return number(l_signals, h_signals, COUNT(l_signals), s, "signal number"); }
int kill(pid_t pid, int sig) { return h_kill(pid, sig ? hsig(sig) : 0); }
int raise(int sig) { return kill(getpid(), sig); }
static _sig_func_ptr handlers[64];
static char wants_info[64];         /* sigaction with SA_SIGINFO */
static void deliver(int h)
{
    int s = number(h_signals, l_signals, COUNT(l_signals), h, "signal");
    if (wants_info[s]) {
        siginfo_t info;
        memset(&info, 0, sizeof info);
        info.si_signo = s;
        ((void (*)(int, siginfo_t *, void *))handlers[s])(s, &info, NULL);
    } else
        handlers[s](s);
}
_sig_func_ptr signal(int sig, _sig_func_ptr f)
{
    _sig_func_ptr old = handlers[sig & 63];
    int own = f != SIG_DFL && f != SIG_IGN;
    if (own) { handlers[sig & 63] = f; wants_info[sig & 63] = 0; }
    void *was = h_signal(hsig(sig), own ? (void *)deliver : (void *)f);
    return was == (void *)deliver ? old : (_sig_func_ptr)was;
}
/* As signal(), which restarts calls: the mask and the other flags do nothing. */
int sigaction(int sig, const struct sigaction *act, struct sigaction *old)
{
    int info = wants_info[sig & 63];
    _sig_func_ptr was = signal(sig, act ? act->sa_handler : SIG_DFL);
    if (was == SIG_ERR) return -1;
    if (act)
        wants_info[sig & 63] = act->sa_handler != SIG_DFL && act->sa_handler != SIG_IGN && (act->sa_flags & SA_SIGINFO);
    else {
        signal(sig, was);
        wants_info[sig & 63] = info;
    }
    if (old) {
        memset(old, 0, sizeof *old);
        old->sa_handler = was;
        if (was != SIG_DFL && was != SIG_IGN) old->sa_flags = SA_RESTART | (info ? SA_SIGINFO : 0);
    }
    return 0;
}
/* Terminals are not here: a program may only ask whether something is one. */
int tcgetattr(int fd, struct termios *t)
{
    (void)t;
    if (isatty(fd)) h_fatal("tcgetattr of a terminal");
    errno = ENOTTY;
    return -1;
}
int tcsetattr(int fd, int how, const struct termios *t) { (void)how; return tcgetattr(fd, (struct termios *)t); }
void cfmakeraw(struct termios *t) { (void)t; h_fatal("cfmakeraw"); }
int sigemptyset(sigset_t *s) { *s = 0; return 0; }
int sigaddset(sigset_t *s, const int n) { *s |= 1ul << n; return 0; }
int pthread_sigmask(int how, const sigset_t *set, sigset_t *old)
{
    int h = how == SIG_BLOCK ? 0 : how == SIG_UNBLOCK ? 1 : 2;  /* Linux's */
    unsigned long in = 0, out = 0;
    for (int i = 0; set && i < COUNT(l_signals); i++)
        if (*set >> l_signals[i] & 1) in |= 1ul << (h_signals[i] - 1);
    h_sigmask(h, set ? &in : NULL, &out);
    if (old) *old = 0;
    for (int i = 0; old && i < COUNT(l_signals); i++)
        if (out >> (h_signals[i] - 1) & 1) *old |= 1ul << l_signals[i];
    return 0;
}
int sigprocmask(int how, const sigset_t *set, sigset_t *old) { return pthread_sigmask(how, set, old); }
pid_t waitpid(pid_t pid, int *st, int opt)
{
    int h = 0;
    long r = h_waitpid(pid, &h, opt);
    if (r > 0 && st) {
        int sig = h & 0x7f;                 /* the same layout, other numbers */
        if (sig && sig != 0x7f) h = (h & ~0x7f) | number(h_signals, l_signals, COUNT(l_signals), sig, "status");
        *st = h;
    }
    return r;
}
extern char **environ;
int execvp(const char *file, char *const argv[]) { return h_exec(file, argv, environ, 1); }
int execv(const char *file, char *const argv[]) { return h_exec(file, argv, environ, 0); }
int execve(const char *f, char *const argv[], char *const envp[]) { return h_exec(f, argv, envp, 0); }

struct __posix_spawnattr { short flags; pid_t pgroup; sigset_t def; };
struct __posix_spawn_file_actions { int n, from[16], to[16]; };
int posix_spawnattr_init(posix_spawnattr_t *a) { *a = calloc(1, sizeof **a); return 0; }
int posix_spawnattr_destroy(posix_spawnattr_t *a) { free(*a); return 0; }
int posix_spawnattr_setflags(posix_spawnattr_t *a, short f) { (*a)->flags = f; return 0; }
int posix_spawnattr_setpgroup(posix_spawnattr_t *a, pid_t p) { (*a)->pgroup = p; return 0; }
int posix_spawnattr_setsigdefault(posix_spawnattr_t *a, const sigset_t *s) { (*a)->def = *s; return 0; }
int posix_spawn_file_actions_init(posix_spawn_file_actions_t *f) { *f = calloc(1, sizeof **f); return 0; }
int posix_spawn_file_actions_destroy(posix_spawn_file_actions_t *f) { free(*f); return 0; }
int posix_spawn_file_actions_adddup2(posix_spawn_file_actions_t *f, int from, int to)
{
    if ((*f)->n == 16) return ENOMEM;
    (*f)->from[(*f)->n] = from;
    (*f)->to[(*f)->n++] = to;
    return 0;
}
int posix_spawnp(pid_t *pid, const char *file, const posix_spawn_file_actions_t *fa,
                 const posix_spawnattr_t *at, char *const argv[], char *const envp[])
{
    int p[2], e = 0;
    if (h_pipe_cloexec(p)) return errno;
    pid_t c = fork();
    if (c == 0) {
        if (at) {
            int known = POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK;
            if ((*at)->flags & ~known) h_fatal("posix_spawnp: flags");
            if ((*at)->flags & POSIX_SPAWN_SETPGROUP) setpgid(0, (*at)->pgroup);
            if ((*at)->flags & POSIX_SPAWN_SETSIGDEF)
                for (int i = 0; i < COUNT(l_signals); i++)
                    if ((*at)->def >> l_signals[i] & 1) signal(l_signals[i], SIG_DFL);
        }
        for (int i = 0; fa && i < (*fa)->n && !e; i++) {
            int from = (*fa)->from[i], to = (*fa)->to[i];
            if (from == to ? h_fcntl(from, 2 /* F_SETFD */, 0) < 0 : dup2(from, to) < 0) e = errno;
        }
        if (!e) h_exec(file, argv, envp ? envp : environ, 1), e = errno;
        h_write(p[1], &e, sizeof e);
        _exit(127);
    }
    h_close(p[1]);
    if (c < 0) e = errno;
    else if (read(p[0], &e, sizeof e) == sizeof e) waitpid(c, NULL, 0);
    else { e = 0; *pid = c; }
    h_close(p[0]);
    return e;
}

/* threads: 63 besides the main one (SHIM_NO_LIMITS=1: more), on the stacks asked for */
struct __pthread { unsigned long h; void *(*f)(void *); void *arg, *res; volatile int state; };
enum { JOINABLE, DETACHED, ENDED };
static struct __pthread main_thread;
static _Thread_local struct __pthread *self;
static int live;
static void *run(void *p)
{
    self = p;
    self->res = self->f(self->arg);
    return NULL;
}
/* After the thread's TLS destructors: only join frees a joinable one. */
static pthread_key_t end_key;
static void ended(void *p)
{
    struct __pthread *t = p;
    if (__sync_val_compare_and_swap(&t->state, JOINABLE, ENDED) == DETACHED) {
        __sync_fetch_and_sub(&live, 1);
        free(t);
    }
}
static void *run0(void *p) { pthread_setspecific(end_key, p); return run(p); }
int pthread_create(pthread_t *out, const pthread_attr_t *a, void *(*f)(void *), void *arg)
{
    if (__sync_add_and_fetch(&live, 1) > 63 && !getenv("SHIM_NO_LIMITS")) { __sync_fetch_and_sub(&live, 1); return EAGAIN; }
    struct __pthread *t = calloc(1, sizeof *t);
    t->f = f; t->arg = arg;
    if (a && a->__detachstate) t->state = DETACHED;
    if (h_thread(&t->h, a && a->__stacksize ? a->__stacksize : 256 * 1024, run0, t)) {
        __sync_fetch_and_sub(&live, 1);
        free(t);
        return EAGAIN;
    }
    if (t->state == DETACHED) h_detach(t->h);
    *out = t;
    return 0;
}
int pthread_join(pthread_t t, void **res)
{
    if (h_join(t->h)) return EINVAL;
    if (res) *res = t->res;
    __sync_fetch_and_sub(&live, 1);
    free(t);
    return 0;
}
int pthread_detach(pthread_t t)
{
    h_detach(t->h);
    if (__sync_val_compare_and_swap(&t->state, JOINABLE, DETACHED) == ENDED) {
        __sync_fetch_and_sub(&live, 1);
        free(t);
    }
    return 0;
}
pthread_t pthread_self(void) { return self ? self : &main_thread; }
int pthread_setname_np(pthread_t t, const char *n) { return h_setname(t->h, n) ? ERANGE : 0; }
int pthread_attr_init(pthread_attr_t *a) { memset(a, 0, sizeof *a); return 0; }
int pthread_attr_destroy(pthread_attr_t *a) { (void)a; return 0; }
int pthread_attr_setstacksize(pthread_attr_t *a, size_t n)
{
    if (n < PTHREAD_STACK_MIN) return EINVAL;
    a->__stacksize = n;
    return 0;
}

/* locks, in LeptOS's objects: their state is a word to wait on */
int pthread_mutexattr_init(pthread_mutexattr_t *a) { memset(a, 0, sizeof *a); return 0; }
int pthread_mutexattr_destroy(pthread_mutexattr_t *a) { (void)a; return 0; }
int pthread_mutexattr_settype(pthread_mutexattr_t *a, int t) { a->__type = t; return 0; }
int pthread_mutex_init(pthread_mutex_t *m, const pthread_mutexattr_t *a)
{
    memset(m, 0, sizeof *m);
    m->__type = a ? a->__type : PTHREAD_MUTEX_NORMAL;
    return 0;
}
int pthread_mutex_destroy(pthread_mutex_t *m) { return m->__word ? EBUSY : 0; }
int pthread_mutex_trylock(pthread_mutex_t *m)
{
    if (m->__type == PTHREAD_MUTEX_RECURSIVE && m->__word && m->__owner == pthread_self()) {
        m->__count++;
        return 0;
    }
    if (__sync_val_compare_and_swap(&m->__word, 0, 1)) return EBUSY;
    m->__owner = pthread_self();
    return 0;
}
int pthread_mutex_lock(pthread_mutex_t *m)
{
    if (!pthread_mutex_trylock(m)) return 0;
    while (__sync_lock_test_and_set(&m->__word, 2)) h_futex_wait(&m->__word, 2, NULL);
    m->__owner = pthread_self();
    return 0;
}
int pthread_mutex_unlock(pthread_mutex_t *m)
{
    if (m->__count) { m->__count--; return 0; }
    m->__owner = NULL;
    if (__sync_fetch_and_and(&m->__word, 0) == 2) h_futex_wake(&m->__word, 1);
    return 0;
}
int pthread_condattr_init(pthread_condattr_t *a) { memset(a, 0, sizeof *a); return 0; }
int pthread_condattr_destroy(pthread_condattr_t *a) { (void)a; return 0; }
int pthread_condattr_setclock(pthread_condattr_t *a, clockid_t c) { a->__clock = (int)c; return 0; }
int pthread_cond_init(pthread_cond_t *c, const pthread_condattr_t *a)
{
    c->__seq = 0;
    c->__clock = a ? a->__clock : 0;
    return 0;
}
int pthread_cond_destroy(pthread_cond_t *c) { (void)c; return 0; }
int pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m)
{
    unsigned s = c->__seq;
    pthread_mutex_unlock(m);
    h_futex_wait(&c->__seq, s, NULL);
    return pthread_mutex_lock(m);
}
int pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *t)
{
    unsigned s = c->__seq;
    int r = 0;
    long now[2];
    pthread_mutex_unlock(m);
    h_now(c->__clock == (int)CLOCK_MONOTONIC, now);
    long left[2] = {t->tv_sec - now[0], t->tv_nsec - now[1]};
    if (left[1] < 0) left[0]--, left[1] += 1000000000;
    if (left[0] >= 0) h_futex_wait(&c->__seq, s, left);
    h_now(c->__clock == (int)CLOCK_MONOTONIC, now);
    if (c->__seq == s && (now[0] > t->tv_sec || (now[0] == t->tv_sec && now[1] >= t->tv_nsec)))
        r = ETIMEDOUT;
    pthread_mutex_lock(m);
    return r;
}
int pthread_cond_signal(pthread_cond_t *c)
{
    __sync_fetch_and_add(&c->__seq, 1);
    h_futex_wake(&c->__seq, 1);
    return 0;
}
int pthread_cond_broadcast(pthread_cond_t *c)
{
    __sync_fetch_and_add(&c->__seq, 1);
    h_futex_wake(&c->__seq, 1 << 30);
    return 0;
}
int pthread_rwlock_rdlock(pthread_rwlock_t *l)
{
    pthread_mutex_lock(&l->__lock);
    while (l->__writer) pthread_cond_wait(&l->__readable, &l->__lock);
    l->__readers++;
    return pthread_mutex_unlock(&l->__lock);
}
int pthread_rwlock_wrlock(pthread_rwlock_t *l)
{
    pthread_mutex_lock(&l->__lock);
    while (l->__writer || l->__readers) pthread_cond_wait(&l->__readable, &l->__lock);
    l->__writer = 1;
    return pthread_mutex_unlock(&l->__lock);
}
int pthread_rwlock_unlock(pthread_rwlock_t *l)
{
    pthread_mutex_lock(&l->__lock);
    if (l->__writer) l->__writer = 0; else l->__readers--;
    pthread_cond_broadcast(&l->__readable);
    return pthread_mutex_unlock(&l->__lock);
}

/* libunwind's last words, before it aborts: to a stream of LeptOS's libc */
struct _reent *__getreent(void) { static struct _reent r; return &r; }
int fprintf(FILE *f, const char *fmt, ...)
{
    char b[1024];
    va_list a;
    (void)f;
    va_start(a, fmt);
    int n = vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    return h_write(2, b, n < (int)sizeof b ? n : (int)sizeof b - 1);
}
size_t fwrite(const void *p, size_t s, size_t n, FILE *f) { (void)f; h_write(2, p, s * n); return n; }
int fflush(FILE *f) { (void)f; return 0; }

__attribute__((constructor)) static void setup(void)
{
    pthread_key_create(&end_key, ended);
    main_thread.h = h_self();
}
