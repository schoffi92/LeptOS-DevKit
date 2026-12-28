/*
 * leptosish.c - LD_PRELOAD for run_host_tests.sh: makes Linux behave as
 * LeptOS does where rsync could notice.
 *
 *   everywhere     a forked child has no sockets; a directory cannot be
 *                  opened; O_NOFOLLOW and O_DIRECTORY are ignored; the *at
 *                  calls, fchmod, fchdir and the like end the program
 *   below $RATFS   as on RatFS: times read 0 and setting them does nothing,
 *                  one link per file, a file is cut only to 0, names have at
 *                  most 123 bytes
 *
 * Only in a program called rsync-leptos: what that starts is left alone.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <execinfo.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include <utime.h>

#define REAL(name) ((__typeof__(&name))dlsym(RTLD_NEXT, #name))

static int on(void)
{
    static int v = -1;
    if (v < 0) v = strcmp(program_invocation_short_name, "rsync-leptos") == 0;
    return v;
}

static int ratfs(const char *path)
{
    const char *r = getenv("RATFS");
    char dir[PATH_MAX], real[PATH_MAX];
    if (!on() || !r) return 0;
    snprintf(dir, sizeof dir, "%s", path);
    char *slash = strrchr(dir, '/');
    if (!slash) strcpy(dir, ".");
    else if (slash == dir) dir[1] = 0;
    else *slash = 0;
    if (!realpath(dir, real)) return 0;
    size_t n = strlen(r);
    return strncmp(real, r, n) == 0 && (real[n] == 0 || real[n] == '/');
}

static int ratfs_fd(int fd)
{
    char link[64], path[PATH_MAX];
    snprintf(link, sizeof link, "/proc/self/fd/%d", fd);
    ssize_t n = readlink(link, path, sizeof path - 1);
    if (n < 0) return 0;
    path[n] = 0;
    return ratfs(path);
}

static int name_too_long(const char *path)
{
    const char *s = strrchr(path, '/');
    return strlen(s ? s + 1 : path) > 123;
}

static int no_times(int r, struct stat *st, int is)
{
    if (r == 0 && is) {
        memset(&st->st_atim, 0, sizeof st->st_atim);
        memset(&st->st_mtim, 0, sizeof st->st_mtim);
        memset(&st->st_ctim, 0, sizeof st->st_ctim);
        st->st_nlink = 1;
    }
    return r;
}

/* stat() and its kin are these in older glibcs, and themselves in newer. */
extern int __xstat(int, const char *, struct stat *), __lxstat(int, const char *, struct stat *), __fxstat(int, int, struct stat *);
int __xstat(int v, const char *p, struct stat *st) { return no_times(REAL(__xstat)(v, p, st), st, ratfs(p)); }
int __lxstat(int v, const char *p, struct stat *st) { return no_times(REAL(__lxstat)(v, p, st), st, ratfs(p)); }
int __fxstat(int v, int fd, struct stat *st) { return no_times(REAL(__fxstat)(v, fd, st), st, ratfs_fd(fd)); }
int __xstat64(int v, const char *p, struct stat64 *st) { return __xstat(v, p, (struct stat *)st); }
int __lxstat64(int v, const char *p, struct stat64 *st) { return __lxstat(v, p, (struct stat *)st); }
int __fxstat64(int v, int fd, struct stat64 *st) { return __fxstat(v, fd, (struct stat *)st); }
#if __GLIBC_PREREQ(2, 33)
#undef stat
#undef lstat
#undef fstat
int stat(const char *p, struct stat *st) { return no_times(REAL(stat)(p, st), st, ratfs(p)); }
int lstat(const char *p, struct stat *st) { return no_times(REAL(lstat)(p, st), st, ratfs(p)); }
int fstat(int fd, struct stat *st) { return no_times(REAL(fstat)(fd, st), st, ratfs_fd(fd)); }
int stat64(const char *p, struct stat64 *st) { return stat(p, (struct stat *)st); }
int lstat64(const char *p, struct stat64 *st) { return lstat(p, (struct stat *)st); }
int fstat64(int fd, struct stat64 *st) { return fstat(fd, (struct stat *)st); }
#endif

int open(const char *path, int flags, ...)
{
    va_list ap;
    va_start(ap, flags);
    int mode = flags & (O_CREAT | __O_TMPFILE) ? va_arg(ap, int) : 0;
    va_end(ap);
    if (on()) {
        struct stat st;
        flags &= ~(O_NOFOLLOW | O_DIRECTORY);
        if (REAL(__xstat)(1, path, &st) == 0 && S_ISDIR(st.st_mode)) { errno = EISDIR; return -1; }
        if (flags & O_CREAT && ratfs(path) && name_too_long(path)) { errno = ENAMETOOLONG; return -1; }
    }
    return REAL(open)(path, flags, mode);
}
int open64(const char *path, int flags, ...)
{
    va_list ap;
    va_start(ap, flags);
    int mode = flags & (O_CREAT | __O_TMPFILE) ? va_arg(ap, int) : 0;
    va_end(ap);
    return open(path, flags, mode);
}

int ftruncate(int fd, off_t size)
{
    struct stat st;
    if (ratfs_fd(fd) && size && REAL(__fxstat)(1, fd, &st) == 0 && size < st.st_size) { errno = EINVAL; return -1; }
    return REAL(ftruncate)(fd, size);
}
int ftruncate64(int fd, off64_t size) { return ftruncate(fd, size); }
int utimes(const char *p, const struct timeval *t) { return ratfs(p) ? 0 : REAL(utimes)(p, t); }
int utime(const char *p, const struct utimbuf *t) { return ratfs(p) ? 0 : REAL(utime)(p, t); }
int futimens(int fd, const struct timespec *t) { return ratfs_fd(fd) ? 0 : REAL(futimens)(fd, t); }
int link(const char *a, const char *b) { if (ratfs(b)) { errno = EPERM; return -1; } return REAL(link)(a, b); }

pid_t fork(void)
{
    pid_t p = REAL(fork)();
    if (p == 0 && on())
        for (int fd = 0; fd < 64; fd++) {
            int t;
            socklen_t n = sizeof t;
            if (getsockopt(fd, SOL_SOCKET, SO_TYPE, &t, &n) == 0) close(fd);
        }
    return p;
}

static int none(const char *what)
{
    if (!on()) { fprintf(stderr, "leptosish: %s in another program\n", what); abort(); }
    void *from[8];
    fprintf(stderr, "leptosish: %s: LeptOS has no such call\n", what);
    backtrace_symbols_fd(from, backtrace(from, 8), 2);
    abort();
}
#define NONE(name, ...) int name(__VA_ARGS__) { if (!on()) { errno = ENOSYS; return -1; } return none(#name); }
NONE(openat, int a, const char *b, int c, ...)
NONE(openat64, int a, const char *b, int c, ...)
NONE(unlinkat, int a, const char *b, int c)
NONE(mkdirat, int a, const char *b, mode_t c)
NONE(renameat, int a, const char *b, int c, const char *d)
NONE(fchmodat, int a, const char *b, mode_t c, int d)
NONE(linkat, int a, const char *b, int c, const char *d, int e)
NONE(symlinkat, const char *a, int b, const char *c)
NONE(fchownat, int a, const char *b, uid_t c, gid_t d, int e)
NONE(utimensat, int a, const char *b, const struct timespec *c, int d)
NONE(fchdir, int a)
NONE(fchmod, int a, mode_t b)
NONE(fchown, int a, uid_t b, gid_t c)
NONE(socketpair, int a, int b, int c, int *d)
