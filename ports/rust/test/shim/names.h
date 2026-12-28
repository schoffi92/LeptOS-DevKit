/* Numbers that LeptOS and Linux both have, with different values: each half
 * of the shim makes a table of its own system's. */
#define ERRNOS \
    X(EPERM) X(ENOENT) X(ESRCH) X(EINTR) X(EIO) X(ENXIO) X(E2BIG) X(ENOEXEC) X(EBADF) X(ECHILD) \
    X(EAGAIN) X(ENOMEM) X(EACCES) X(EFAULT) X(EBUSY) X(EEXIST) X(EXDEV) X(ENODEV) X(ENOTDIR) \
    X(EISDIR) X(EINVAL) X(ENFILE) X(EMFILE) X(ENOTTY) X(ETXTBSY) X(EFBIG) X(ENOSPC) X(ESPIPE) \
    X(EROFS) X(EMLINK) X(EPIPE) X(EDOM) X(ERANGE) X(EDEADLK) X(ENAMETOOLONG) X(ENOSYS) \
    X(ENOTEMPTY) X(ELOOP) X(ENODATA) X(EPROTO) X(EOVERFLOW) X(EILSEQ) X(ENOTSOCK) \
    X(EDESTADDRREQ) X(EMSGSIZE) X(EPROTOTYPE) X(ENOPROTOOPT) X(EPROTONOSUPPORT) X(EOPNOTSUPP) \
    X(EAFNOSUPPORT) X(EADDRINUSE) X(EADDRNOTAVAIL) X(ENETDOWN) X(ENETUNREACH) X(ENETRESET) \
    X(ECONNABORTED) X(ECONNRESET) X(ENOBUFS) X(EISCONN) X(ENOTCONN) X(ETIMEDOUT) \
    X(ECONNREFUSED) X(EHOSTUNREACH) X(EALREADY) X(EINPROGRESS) X(ESTALE) X(EDQUOT) X(ECANCELED)
#define SIGNALS \
    X(SIGHUP) X(SIGINT) X(SIGQUIT) X(SIGILL) X(SIGTRAP) X(SIGABRT) X(SIGBUS) X(SIGFPE) \
    X(SIGKILL) X(SIGUSR1) X(SIGSEGV) X(SIGUSR2) X(SIGPIPE) X(SIGALRM) X(SIGTERM) X(SIGCHLD) \
    X(SIGCONT) X(SIGSTOP) X(SIGTSTP) X(SIGTTIN) X(SIGTTOU)
#define OFLAGS \
    X(O_WRONLY) X(O_RDWR) X(O_APPEND) X(O_CREAT) X(O_TRUNC) X(O_EXCL) X(O_NONBLOCK) \
    X(O_CLOEXEC) X(O_NOFOLLOW) X(O_DIRECTORY)
#define SYSCONFS X(_SC_PAGESIZE) X(_SC_NPROCESSORS_ONLN) X(_SC_OPEN_MAX) X(_SC_IOV_MAX)
#define MAPS X(MAP_PRIVATE) X(MAP_SHARED) X(MAP_FIXED) X(MAP_ANONYMOUS)
#define FCNTLS X(F_DUPFD) X(F_GETFD) X(F_SETFD) X(F_GETFL) X(F_SETFL) X(F_DUPFD_CLOEXEC)
#define IOCTLS X(FIONBIO) X(FIONREAD) X(TIOCGWINSZ)

#pragma GCC visibility push(hidden)
/* The same types on both sides. Failure: -1 (or 0) and Linux's errno. */
struct nstat { long dev, ino, mode, nlink, uid, gid, rdev, size, blksize, blocks, t[6]; };
struct nuser { char *name, *passwd, *gecos, *dir, *shell; int uid, gid; };
extern const int h_errnos[], h_signals[], h_oflags[], h_sysconfs[], h_maps[], h_fcntls[], h_ioctls[];
extern const int l_errnos[], l_signals[], l_oflags[], l_sysconfs[], l_maps[], l_fcntls[], l_ioctls[];
int *h_errno_p(void);
int h_user(const char *name, int uid, char *buf, unsigned long n, struct nuser *u);
int h_group(const char *name, struct nuser *u);
long h_open(const char *path, int flags, int mode);
int h_stat(int how, int fd, const char *path, struct nstat *st);
long h_fcntl(int fd, int cmd, long arg);
long h_ioctl(int fd, int cmd, void *arg);
void *h_mmap(void *a, unsigned long n, int prot, int flags, int fd, long off);
int h_mprotect(void *a, unsigned long n, int prot);
void h_futex_wait(volatile unsigned *p, unsigned v, const long *left);
void h_futex_wake(volatile unsigned *p, int n);
void h_now(int monotonic, long t[2]);
long h_waitpid(int pid, int *st, int opt);
int h_kill(int pid, int sig);
void *h_signal(int sig, void *f);
int h_opendir(const char *path);
int h_nextdir(int fd, char *buf, int *pos, int *len, unsigned long *ino, int *isdir, char *name);
int h_rewind(int fd);
void h_close(int fd);
int h_utimens(int fd, const char *path, const long t[4], int nofollow);
void h_sigmask(int how, const unsigned long *in, unsigned long *out);
char *h_realpath(const char *p, char *b);
int h_thread(unsigned long *h, unsigned long stack, void *(*f)(void *), void *arg);
int h_join(unsigned long h);
int h_detach(unsigned long h);
unsigned long h_self(void);
int h_setname(unsigned long h, const char *name);
long h_sysconf(int name);
int h_uname(char *sys, char *node, char *rel, char *ver, char *mach, int n);
int h_exec(const char *file, char *const argv[], char *const envp[], int search);
void h_fatal(const char *what);
long h_write(int fd, const void *p, unsigned long n);
int h_pipe_cloexec(int p[2]);
int h_strerror(int e, char *buf, unsigned long n);
long h_chown(const char *p, int uid, int gid, int nofollow);
#pragma GCC visibility pop
