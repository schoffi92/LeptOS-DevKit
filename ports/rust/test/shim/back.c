/* back.c - the half of the test shim that is Linux's: what front.c asks for,
 * by system calls (a call of open() here would be front.c's), and the start of
 * the program, which LeptOS's crt1.o hands to posix_start_dyn. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/futex.h>
#include <grp.h>
#include <pthread.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>
#include "names.h"

#define X(n) n,
const int h_errnos[] = {ERRNOS 0}, h_signals[] = {SIGNALS 0}, h_oflags[] = {OFLAGS 0},
    h_sysconfs[] = {SYSCONFS 0}, h_maps[] = {MAPS 0}, h_fcntls[] = {FCNTLS 0},
    h_ioctls[] = {IOCTLS 0};
#undef X

static void *real(const char *name)
{
    static void *c, *p;
    if (!c) c = dlopen("libc.so.6", RTLD_NOW), p = dlopen("libpthread.so.0", RTLD_NOW);
    void *f = p ? dlsym(p, name) : NULL;
    if (!f) f = dlsym(c, name);
    if (!f) h_fatal(name);
    return f;
}
extern int __xpg_strerror_r(int, char *, size_t);
#define REAL(n) ((__typeof__(&n))real(#n))

int *h_errno_p(void) { return &errno; }
void h_fatal(const char *what)
{
    dprintf(2, "test shim: not known: %s\n", what);
    syscall(SYS_exit_group, 126);
}
/* LeptOS opens no folder this way. */
long h_open(const char *p, int fl, int mode)
{
    struct stat s;
    long fd = syscall(SYS_open, p, fl, mode);
    if (fd >= 0 && !syscall(SYS_fstat, fd, &s) && S_ISDIR(s.st_mode)) {
        syscall(SYS_close, fd);
        errno = EISDIR;
        return -1;
    }
    return fd;
}
int h_stat(int how, int fd, const char *path, struct nstat *n)
{
    struct stat s;
    long r = how == 2 ? syscall(SYS_fstat, fd, &s) : syscall(how ? SYS_lstat : SYS_stat, path, &s);
    if (r) return -1;
    *n = (struct nstat){s.st_dev, s.st_ino, s.st_mode, s.st_nlink, s.st_uid, s.st_gid, s.st_rdev,
                        s.st_size, s.st_blksize, s.st_blocks,
                        {s.st_atim.tv_sec, s.st_atim.tv_nsec, s.st_mtim.tv_sec, s.st_mtim.tv_nsec,
                         s.st_ctim.tv_sec, s.st_ctim.tv_nsec}};
    return 0;
}
long h_chown(const char *p, int u, int g, int nofollow)
{
    return syscall(nofollow ? SYS_lchown : SYS_chown, p, u, g);
}
long h_fcntl(int fd, int cmd, long arg) { return syscall(SYS_fcntl, fd, cmd, arg); }
long h_ioctl(int fd, int cmd, void *arg) { return syscall(SYS_ioctl, fd, cmd, arg); }
void *h_mmap(void *a, unsigned long n, int prot, int fl, int fd, long off)
{
    return (void *)syscall(SYS_mmap, a, n, prot, fl, fd, off);
}
int h_mprotect(void *a, unsigned long n, int prot) { return syscall(SYS_mprotect, a, n, prot); }
void h_futex_wait(volatile unsigned *p, unsigned v, const long *left)
{
    int e = errno;
    syscall(SYS_futex, p, FUTEX_WAIT_PRIVATE, v, left, NULL, 0);
    errno = e;
}
void h_futex_wake(volatile unsigned *p, int n)
{
    int e = errno;
    syscall(SYS_futex, p, FUTEX_WAKE_PRIVATE, n, NULL, NULL, 0);
    errno = e;
}
void h_now(int mono, long t[2]) { syscall(SYS_clock_gettime, mono ? CLOCK_MONOTONIC : CLOCK_REALTIME, t); }
long h_waitpid(int pid, int *st, int opt) { return syscall(SYS_wait4, pid, st, opt, NULL); }
int h_kill(int pid, int sig) { return syscall(SYS_kill, pid, sig); }
void *h_signal(int sig, void *f)
{
    return (void *)REAL(signal)(sig, (sighandler_t)f);
}
int h_opendir(const char *p) { return syscall(SYS_open, p, O_RDONLY | O_DIRECTORY | O_CLOEXEC); }
int h_nextdir(int fd, char *buf, int *pos, int *len, unsigned long *ino, int *isdir, char *name)
{
    struct d { unsigned long ino; long off; unsigned short n; unsigned char type; char name[]; } *d;
    if (*pos >= *len) {
        long n = syscall(SYS_getdents64, fd, buf, 4096);
        *pos = 0;
        *len = n > 0 ? n : 0;
        if (n <= 0) return 0;
    }
    d = (struct d *)(buf + *pos);
    *pos += d->n;
    *ino = d->ino;
    *isdir = d->type == 4;
    strcpy(name, d->name);
    return 1;
}
char *h_realpath(const char *p, char *b) { return REAL(realpath)(p, b); }
int h_utimens(int fd, const char *path, const long t[4], int nofollow)
{
    return syscall(SYS_utimensat, path ? AT_FDCWD : fd, path, t, nofollow ? AT_SYMLINK_NOFOLLOW : 0);
}
void h_sigmask(int how, const unsigned long *in, unsigned long *out)
{
    syscall(SYS_rt_sigprocmask, how, in, out, 8);
}
void h_close(int fd) { syscall(SYS_close, fd); }
int h_pipe_cloexec(int p[2]) { return syscall(SYS_pipe2, p, O_CLOEXEC); }
long h_write(int fd, const void *p, unsigned long n) { return syscall(SYS_write, fd, p, n); }
int h_strerror(int e, char *buf, unsigned long n) { return REAL(__xpg_strerror_r)(e, buf, n); }
/* LeptOS has one CPU (SHIM_CPUS=n: n of them, for more threads). */
long h_sysconf(int name)
{
    const char *n = getenv("SHIM_CPUS");
    if (name == _SC_NPROCESSORS_ONLN) return n ? atoi(n) : 1;
    return name == _SC_IOV_MAX ? 64 : REAL(sysconf)(name);
}
int h_uname(char *s, char *no, char *r, char *v, char *m, int n)
{
    struct utsname u;
    if (syscall(SYS_uname, &u)) return -1;
    snprintf(s, n, "LeptOS"); snprintf(no, n, "%s", u.nodename); snprintf(r, n, "%s", u.release);
    snprintf(v, n, "%s", u.version); snprintf(m, n, "%s", u.machine);
    return 0;
}
int h_user(const char *name, int uid, char *buf, unsigned long n, struct nuser *u)
{
    struct passwd p, *r = NULL;
    int e = name ? REAL(getpwnam_r)(name, &p, buf, n, &r) : REAL(getpwuid_r)(uid, &p, buf, n, &r);
    if (r) *u = (struct nuser){p.pw_name, p.pw_passwd, p.pw_gecos, p.pw_dir, p.pw_shell, p.pw_uid, p.pw_gid};
    return r ? 0 : e ? e : -1;
}
int h_group(const char *name, struct nuser *u)
{
    struct group *g = REAL(getgrnam)(name);
    if (g) *u = (struct nuser){.name = g->gr_name, .passwd = g->gr_passwd, .gid = g->gr_gid};
    return g ? 0 : -1;
}
int h_thread(unsigned long *h, unsigned long stack, void *(*f)(void *), void *arg)
{
    pthread_attr_t a;
    REAL(pthread_attr_init)(&a);
    if (REAL(pthread_attr_setstacksize)(&a, stack)) h_fatal("stack size");
    int r = REAL(pthread_create)(h, &a, f, arg);
    REAL(pthread_attr_destroy)(&a);
    return r;
}
int h_join(unsigned long h) { return REAL(pthread_join)(h, NULL); }
int h_detach(unsigned long h) { return REAL(pthread_detach)(h); }
unsigned long h_self(void) { return REAL(pthread_self)(); }
int h_setname(unsigned long h, const char *n) { return REAL(pthread_setname_np)(h, n); }

/* A program for LeptOS names /lib/ld.so, which is not here: this machine's,
 * with the folder this shim is in. */
static int exec_one(const char *path, char *const argv[], char *const envp[])
{
    char b[4096] = {0}, dir[4096];
    int fd = syscall(SYS_open, path, O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        long n = syscall(SYS_read, fd, b, sizeof b - 1);
        syscall(SYS_close, fd);
        if (n > 64 && !memcmp(b, ELFMAG, 4) && memmem(b, n, "/lib/ld.so", 11) &&
            !syscall(SYS_access, path, X_OK)) {
            Dl_info i;
            int c = 0;
            while (argv[c]) c++;
            dladdr((void *)exec_one, &i);
            snprintf(dir, sizeof dir, "%s", i.dli_fname);
            *strrchr(dir, '/') = 0;
            char *v[c + 5];
            v[0] = "ld-linux-x86-64.so.2"; v[1] = "--library-path"; v[2] = dir; v[3] = (char *)path;
            for (int k = 1; k <= c; k++) v[3 + k] = argv[k];
            if (c == 0) v[4] = NULL;
            return syscall(SYS_execve, "/lib64/ld-linux-x86-64.so.2", v, envp);
        }
    }
    return syscall(SYS_execve, path, argv, envp);
}
int h_exec(const char *file, char *const argv[], char *const envp[], int search)
{
    /* LeptOS's limits (RAT_ARGS_MAX, RAT_ARGC_MAX, RAT_ENVC_MAX) */
    unsigned long bytes = 0, n = 0, ne = 0;
    for (; argv[n]; n++) bytes += strlen(argv[n]) + 1;
    for (; envp[ne]; ne++) bytes += strlen(envp[ne]) + 1;
    if ((bytes > 4096 || n > 64 || ne > 64) && !getenv("SHIM_NO_LIMITS")) { errno = E2BIG; return -1; }
    if (!search || strchr(file, '/')) return exec_one(file, argv, envp);
    const char *p = getenv("PATH");
    char b[4096];
    int e = ENOENT;
    for (p = p ? p : "/bin"; *p; p += strcspn(p, ":"), p += *p == ':') {
        snprintf(b, sizeof b, "%.*s/%s", (int)strcspn(p, ":"), p, file);
        exec_one(b, argv, envp);
        if (errno != ENOENT && errno != ENOTDIR) e = errno;
    }
    errno = e;
    return -1;
}

/* LeptOS's crt1.o calls posix_start_dyn with the entry's stack (argc, argv, the
 * environment, as Linux lays them out) 24 bytes above the return address. The
 * main thread has as much stack as the program's posix_stack_size says, or
 * 16 KiB, and 32 descriptors (SHIM_NO_LIMITS=1: as many as here). */
static struct { int argc; char **argv, **envp; int (*fn)(int, char **, char **); } prog;
static void *run_main(void *p) { (void)p; exit(prog.fn(prog.argc, prog.argv, prog.envp)); }
__attribute__((used)) static void start(long *sp)
{
    struct rlimit l = {32, 32};
    unsigned long *size = dlsym(RTLD_DEFAULT, "posix_stack_size"), h;
    prog.argc = (int)sp[0];
    prog.argv = (char **)(sp + 1);
    prog.envp = prog.argv + prog.argc + 1;
    prog.fn = (int (*)(int, char **, char **))dlsym(RTLD_DEFAULT, "main");
    if (!prog.fn) h_fatal("no main in the program");
    if (!getenv("SHIM_NO_LIMITS")) syscall(SYS_setrlimit, RLIMIT_NOFILE, &l);
    if (h_thread(&h, size ? *size : 16384, run_main, NULL)) h_fatal("the main thread's stack");
    h_join(h);
}
__asm__(".globl posix_start_dyn\n.type posix_start_dyn,@function\nposix_start_dyn:\n"
        "  leaq 24(%rsp), %rdi\n  andq $-16, %rsp\n  call start\n  hlt\n");
