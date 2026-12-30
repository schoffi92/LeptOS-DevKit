/*
 * leptrun - run a LeptOS program, with LeptOS's own libraries (libc.so,
 * libgfx.so, ...), on Linux inside the devkit's simulator.
 *
 *   leptrun [-t] [-u uid] libdir program [args...]    started by the simulator's sh
 *
 * The simulator's servers (display, inputd, clipd, the file system) are
 * LeptOS's own, but it starts only programs built for the PC. This is such
 * a program: it loads a LeptOS one the way ld.so does, and answers its
 * kernel calls. LeptOS's calls are `int 0x80`, which a seccomp filter turns
 * into a SIGSYS; the handler does the call: memory, threads, futexes and
 * the clock with Linux's own system calls, the rest by asking simkernel, as
 * the simulator's programs do. The network, which the simulator lacks, is
 * here: a stand-in for netd ("net") on Linux's sockets.
 *
 * A program may start another (posix_spawn): that is leptrun again.
 *
 * libdir holds the libraries (the devkit's lib/); -t shows every call. For
 * After start-up nothing here may use glibc's TLS (errno, stdio, malloc):
 * the FS register is then LeptOS's.
 */
#define _GNU_SOURCE
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/futex.h>
#include <linux/seccomp.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

#include "rat/abi.h"
#include "rat/cpuinfo.h"
#include "rat/net.h"

/* ---- Raw system calls -------------------------------------------------- */

static inline long sc6(long n, long a, long b, long c, long d, long e, long f)
{
    long r;
    register long r10 __asm__("r10") = d, r8 __asm__("r8") = e, r9 __asm__("r9") = f;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9)
                     : "rcx", "r11", "memory");
    return r;
}
#define SC(n, ...) SC_(n, ##__VA_ARGS__, 0, 0, 0, 0, 0, 0)
#define SC_(n, a, b, c, d, e, f, ...) \
    sc6(n, (long)(a), (long)(b), (long)(c), (long)(d), (long)(e), (long)(f))

static void say(const char *s) { SC(SYS_write, 2, s, strlen(s)); }
static void sayx(uint64_t v)
{
    char b[19] = "0x";
    for (int i = 0; i < 16; i++) b[2 + i] = "0123456789abcdef"[v >> (60 - 4 * i) & 15];
    SC(SYS_write, 2, b, 18);
}
static void fatal(const char *s) { say("leptrun: "); say(s); say("\n"); SC(SYS_exit_group, 125); }

/* ---- simkernel --------------------------------------------------------- */

struct req { uint32_t op, len; uint64_t a[4]; };
struct rep { int64_t result; uint32_t len, pad; uint64_t r[4]; };

static struct sockaddr_un sim_addr;
static uint64_t my_pid, start_ns;
static struct conn { volatile int tid; int fd; } conns[128];

static void put(int fd, const void *p, size_t n)
{
    while (n) {
        long k = SC(SYS_sendto, fd, p, n, MSG_NOSIGNAL, 0, 0);
        if (k == -EINTR) continue;
        if (k <= 0) SC(SYS_exit_group, 124);        /* the simulator ended */
        p = (const char *)p + k; n -= k;
    }
}
static void get(int fd, void *p, size_t n)
{
    while (n) {
        long k = SC(SYS_read, fd, p, n);
        if (k == -EINTR) continue;
        if (k <= 0) SC(SYS_exit_group, 124);
        p = (char *)p + k; n -= k;
    }
}
/* One question on fd; at most cap bytes of the answer's payload go to out. */
static int64_t ask(int fd, struct req *q, const void *payload, void *out, size_t cap, struct rep *r)
{
    struct rep tmp;
    if (!r) r = &tmp;
    put(fd, q, sizeof *q);
    if (q->len) put(fd, payload, q->len);
    get(fd, r, sizeof *r);
    size_t left = r->len, n = left < cap ? left : cap;
    if (n) get(fd, out, n);
    left -= n;
    char skip[256];
    while (left) { n = left < sizeof skip ? left : sizeof skip; get(fd, skip, n); left -= n; }
    return r->result;
}
static int my_conn(void)
{
    int tid = SC(SYS_gettid);
    for (int i = 0; i < 128; i++) if (conns[i].tid == tid) return conns[i].fd;
    int fd = SC(SYS_socket, AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    int hi = SC(SYS_fcntl, fd, F_DUPFD_CLOEXEC, 500);
    SC(SYS_close, fd);
    if (SC(SYS_connect, hi, &sim_addr, sizeof sim_addr) < 0) fatal("cannot reach simkernel");
    struct req q = { .op = my_pid ? 0x65 : 0x64 };
    struct rep r;
    static const char name[] = "leptrun";
    if (my_pid) q.a[0] = my_pid;
    else { q.a[1] = SC(SYS_getpid); q.len = sizeof name - 1; }
    if (ask(hi, &q, name, NULL, 0, &r) < 0) fatal("simkernel refused us");
    if (!my_pid) { my_pid = r.result; start_ns = r.r[2]; }
    for (int i = 0; i < 128; i++)
        if (__sync_bool_compare_and_swap(&conns[i].tid, 0, -1)) {
            conns[i].fd = hi;
            conns[i].tid = tid;
            return hi;
        }
    fatal("too many threads");
    return -1;
}
static void drop_conn(void)
{
    int tid = SC(SYS_gettid);
    for (int i = 0; i < 128; i++)
        if (conns[i].tid == tid) { SC(SYS_close, conns[i].fd); conns[i].tid = 0; }
}

/* ---- Shared memory ----------------------------------------------------- */

/* path: the host's file. id 0: a parent's (RAT_SPAWN_KEEP), path is our own
   link to it, which goes when we end. */
static struct shm { uint64_t addr, id, size; char path[64]; } shms[256];

static uint64_t map_shm(const char *name, uint64_t id, uint64_t size, int ro)
{
    char path[128] = "/dev/shm/";
    strncat(path, name[0] == '/' ? name + 1 : name, 100);
    long fd = SC(SYS_open, path, ro ? O_RDONLY : O_RDWR, 0);
    if (fd < 0) return RAT_EPERM;
    size = (size + 4095) & ~4095ull;
    long a = SC(SYS_mmap, 0, size, ro ? PROT_READ : PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    SC(SYS_close, fd);
    if (a < 0 && a > -4096) return RAT_ENOSPC;
    for (int i = 0; i < 256; i++)
        if (__sync_bool_compare_and_swap(&shms[i].addr, 0, a)) {
            shms[i].id = id; shms[i].size = size;
            strncpy(shms[i].path, path, sizeof shms[i].path - 1);
            return a;
        }
    fatal("too many shared memory objects");
    return 0;
}

static void drop_kept(void)
{
    for (int i = 0; i < 256; i++)
        if (shms[i].addr && !shms[i].id) SC(SYS_unlink, shms[i].path);
}

static char *hex(char *t, uint64_t v)
{
    for (int i = 60; i >= 0; i -= 4) *t++ = "0123456789abcdef"[v >> i & 15];
    *t = 0;
    return t;
}

/* The mappings that a child gets at the same addresses: links to them,
   LINK-N each, and for its command line "ADDRESS SIZE" in hex, for each. */
static void keep_for_child(const uint64_t *keep, const char *link, char *list)
{
    int n = 0;
    for (int k = 0; k < RAT_EXEC_KEEP; k++)
        for (int i = 0; i < 256 && keep[k]; i++)
            if (shms[i].addr == keep[k]) {
                char to[80];
                strcpy(to, link); strcat(to, "-0"); to[strlen(to) - 1] += n++;
                if (SC(SYS_link, shms[i].path, to)) fatal("cannot share memory with a child");
                list = hex(list, shms[i].addr); *list++ = ' ';
                list = hex(list, shms[i].size); *list++ = ' '; *list = 0;
                break;
            }
}

/* In the child, before anything else takes those addresses. */
static void take_kept(const char *link, const char *list)
{
    for (int n = 0; *list; n++) {
        struct shm *s = &shms[n];
        char *end;
        s->addr = strtoull(list, &end, 16);
        s->size = strtoull(end, &end, 16);
        list = end + 1;
        snprintf(s->path, sizeof s->path, "%s-%d", link, n);
        int fd = open(s->path, O_RDWR | O_CLOEXEC);
        if (fd < 0 || mmap((void *)s->addr, s->size, PROT_READ | PROT_WRITE,
                           MAP_SHARED | MAP_FIXED_NOREPLACE, fd, 0) != (void *)s->addr)
            fatal("cannot map the parent's shared memory");
        close(fd);
    }
}

/* ---- netd: a handle is a Linux descriptor ------------------------------ */

#define NETD_PID 0x7ffffff0

static int64_t rat_err(long e)
{
    switch (-e) {
    case EAGAIN: return RAT_EAGAIN;
    case ECONNREFUSED: return RAT_ECONNREFUSED;
    case ECONNRESET: case ENOTCONN: case EPIPE: return RAT_ECONNRESET;
    case EADDRINUSE: return RAT_EADDRINUSE;
    case EACCES: return RAT_EPERM;
    case EBADF: return RAT_EBADF;
    case ETIMEDOUT: case EINPROGRESS: return RAT_ETIMEOUT;
    default: return RAT_EINVAL;
    }
}
static int wait_fd(int fd, int events, uint32_t ms)
{
    struct pollfd p = { fd, events, 0 };
    long n;
    do n = SC(SYS_poll, &p, 1, ms ? (int)ms : -1); while (n == -EINTR);
    return n > 0;
}
static int64_t net_call(const struct net_request *q, struct net_reply *r, size_t room)
{
    struct sockaddr_in sa = { .sin_family = AF_INET };
    unsigned len = sizeof sa;
    int fd = q->handle, one = 1;
    long n;
    memset(r, 0, sizeof *r);
    size_t max = room - sizeof *r;
    switch (q->op) {
    case NET_INFO:
        r->link_up = 1; r->ip = NET_IP(127, 0, 0, 1); r->netmask = 0xFF000000;
        break;
    case NET_RESOLVE:               /* the tests' only name */
        if (strcmp(q->name, "leptos-test") == 0) r->ip = NET_IP(127, 0, 0, 1);
        else r->status = RAT_ENOENT;
        break;
    case NET_TCP_CONNECT:
        fd = SC(SYS_socket, AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        sa.sin_port = htons(q->port); sa.sin_addr.s_addr = htonl(q->ip);
        n = SC(SYS_connect, fd, &sa, sizeof sa);
        if (n == -EINPROGRESS) {
            int err = ETIMEDOUT;
            unsigned l = sizeof err;
            if (wait_fd(fd, POLLOUT, q->timeout_ms ? q->timeout_ms : 20000))
                SC(SYS_getsockopt, fd, SOL_SOCKET, SO_ERROR, &err, &l);
            n = -err;
        }
        if (n < 0) { r->status = rat_err(n); SC(SYS_close, fd); break; }
        SC(SYS_getsockname, fd, &sa, &len);
        r->handle = fd; r->local_port = ntohs(sa.sin_port);
        break;
    case NET_TCP_LISTEN:
        fd = SC(SYS_socket, AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        SC(SYS_setsockopt, fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        sa.sin_port = htons(q->port); sa.sin_addr.s_addr = htonl(0x7F000001);
        n = SC(SYS_bind, fd, &sa, sizeof sa);
        if (n == 0) n = SC(SYS_listen, fd, q->size);
        if (n < 0) { r->status = rat_err(n); SC(SYS_close, fd); break; }
        SC(SYS_getsockname, fd, &sa, &len);
        r->handle = fd; r->local_port = ntohs(sa.sin_port);
        break;
    case NET_TCP_ACCEPT:
        for (;;) {
            n = SC(SYS_accept4, fd, &sa, &len, SOCK_NONBLOCK | SOCK_CLOEXEC);
            if (n != -EAGAIN || q->flags & NET_NOWAIT) break;
            if (!wait_fd(fd, POLLIN, q->timeout_ms)) { n = -ETIMEDOUT; break; }
        }
        if (n < 0) { r->status = rat_err(n); break; }
        SC(SYS_setsockopt, n, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        r->handle = n; r->ip = ntohl(sa.sin_addr.s_addr); r->port = ntohs(sa.sin_port);
        break;
    case NET_TCP_SEND: {
        uint32_t done = 0;
        while (done < q->size) {
            n = SC(SYS_sendto, fd, q->data + done, q->size - done, MSG_NOSIGNAL, 0, 0);
            if (n == -EINTR) continue;
            if (n == -EAGAIN) {
                if (q->flags & NET_NOWAIT) break;
                if (!wait_fd(fd, POLLOUT, q->timeout_ms)) { n = -ETIMEDOUT; break; }
                continue;
            }
            if (n < 0) break;
            done += n;
        }
        r->len = done;
        if (!done && q->size) r->status = rat_err(n);
        break;
    }
    case NET_TCP_RECV:
        for (;;) {
            n = SC(SYS_read, fd, r->data, q->size < max ? q->size : max);
            if (n != -EAGAIN || q->flags & NET_NOWAIT) break;
            if (!wait_fd(fd, POLLIN, q->timeout_ms)) { n = -ETIMEDOUT; break; }
        }
        if (n < 0) r->status = rat_err(n);
        else r->len = n;
        return sizeof *r + r->len;
    case NET_TCP_SHUTDOWN: r->status = SC(SYS_shutdown, fd, SHUT_WR) ? RAT_ECONNRESET : 0; break;
    case NET_TCP_CLOSE: r->status = SC(SYS_close, fd) ? RAT_EBADF : 0; break;
    case NET_POLL: {
        const struct net_poll *in = (const void *)q->data;
        struct net_poll *out = (void *)r->data;
        struct pollfd p[NET_POLL_MAX];
        uint32_t c = q->size;
        for (uint32_t i = 0; i < c; i++)
            p[i] = (struct pollfd){ in[i].handle, in[i].events, 0 };
        int ms = q->flags & NET_NOWAIT ? 0 : q->timeout_ms ? (int)q->timeout_ms : -1;
        n = SC(SYS_poll, p, c, ms);
        for (uint32_t i = 0; i < c; i++) {
            out[i] = in[i];
            out[i].revents = p[i].revents;
        }
        r->status = n < 0 ? 0 : n;
        r->len = c;                     /* (libc reads that many) */
        return sizeof *r + c * sizeof *out;
    }
    default: r->status = RAT_EINVAL;
    }
    return sizeof *r;
}

/* ---- Threads ----------------------------------------------------------- */

long clone_thread(long flags, void *stack, void *ptid, void *ctid, long tls, void *entry, void *arg);
__asm__(
    ".text\n.globl clone_thread\nclone_thread:\n"
    "    mov %rcx, %r10\n"          /* ctid; r8 is tls already */
    "    mov 8(%rsp), %rax\n"       /* arg: the 7th */
    "    sub $16, %rsi\n"
    "    mov %r9, (%rsi)\n"
    "    mov %rax, 8(%rsi)\n"
    "    mov $56, %eax\n"
    "    syscall\n"
    "    test %rax, %rax\n"
    "    jnz 1f\n"
    "    xor %ebp, %ebp\n"
    "    pop %rax\n"
    "    pop %rdi\n"
    "    sub $8, %rsp\n"            /* as after a call */
    "    jmp *%rax\n"
    "1:  ret\n"
    /* thread_gone(done): the last instructions touch no stack */
    ".globl thread_gone\nthread_gone:\n"
    "    test %rdi, %rdi\n    jz 2f\n"
    "    movl $1, (%rdi)\n"
    "    mov $129, %esi\n    mov $0x7fffffff, %edx\n    mov $202, %eax\n    syscall\n"
    "2:  xor %edi, %edi\n    mov $60, %eax\n    syscall\n    hlt\n");
void thread_gone(void *done);

/* ---- The kernel -------------------------------------------------------- */

static volatile int term_pending;
static int trace;

static uint64_t now_ns(void)
{
    struct timespec t;
    SC(SYS_clock_gettime, CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000ull + t.tv_nsec;
}
static struct timespec *ms_ts(struct timespec *t, uint64_t ms)
{
    t->tv_sec = ms / 1000; t->tv_nsec = ms % 1000 * 1000000;
    return t;
}

/* A child: the simulator can start only a program for the PC, so that is
   leptrun again, with the LeptOS program in a file that it deletes. It
   starts suspended if asked to, and the C library hands it its files. */
static const char *libdir;

static int64_t spawn(const struct rat_spawn *sp)
{
    static volatile int count;
    char path[64] = "/dev/shm/leptrun-", *t = path + strlen(path);
    uint64_t id = (uint64_t)SC(SYS_getpid) << 16 | (__sync_add_and_fetch(&count, 1) & 0xFFFF);
    hex(t, id);
    int fd = SC(SYS_open, path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) return RAT_ENOSPC;
    for (uint64_t done = 0; done < sp->image_size;) {
        long k = SC(SYS_write, fd, sp->image + done, sp->image_size - done);
        if (k <= 0) { SC(SYS_close, fd); SC(SYS_unlink, path); return RAT_ENOSPC; }
        done += k;
    }
    SC(SYS_close, fd);

    int me = SC(SYS_open, "/proc/self/exe", O_RDONLY | O_CLOEXEC, 0);
    long size = SC(SYS_lseek, me, 0, SEEK_END);
    char kept[RAT_EXEC_KEEP * 34 + 1] = "";
    if (sp->flags & RAT_SPAWN_KEEP) keep_for_child(sp->keep, path, kept);
    const char *mine[] = { "leptrun", "-x", path, kept, libdir };
    enum { MINE = sizeof mine / sizeof *mine };
    size_t more = 0, at = 16;
    for (int i = 0; i < MINE; i++) more += strlen(mine[i]) + 1;
    size_t len = 16 + more + sp->args_size + size;
    char *m = (char *)SC(SYS_mmap, 0, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    strncpy(m, (const char *)sp->name, 15);
    for (int i = 0; i < MINE; i++) { memcpy(m + at, mine[i], strlen(mine[i]) + 1); at += strlen(mine[i]) + 1; }
    memcpy(m + at, (void *)sp->args, sp->args_size);
    at += sp->args_size;
    for (long done = 0; done < size;) done += SC(SYS_pread64, me, m + at + done, size - done, done);
    SC(SYS_close, me);
    struct req q = { .op = SYS_SPAWN, .len = len, .a = { sp->flags & ~(uint64_t)RAT_SPAWN_KEEP, sp->uid | sp->gid << 32,
                     more + sp->args_size, (sp->argc + MINE) | sp->envc << 32 } };
    int64_t pid = ask(my_conn(), &q, m, NULL, 0, NULL);
    SC(SYS_munmap, m, len);
    if (pid < 0) SC(SYS_unlink, path);
    return pid;
}

/* The processors this program may use, a bit each; LeptOS has 32 at most. */
static uint32_t processors(void)
{
    uint64_t m[16] = { 0 };
    return SC(SYS_sched_getaffinity, 0, sizeof m, m) > 0 && (uint32_t)m[0] ? (uint32_t)m[0] : 1;
}

/* SYS_CPUINFO: that many, numbered from 0, all running. */
static int64_t cpuinfo(uint64_t index, struct rat_cpu *out)
{
    uint32_t count = __builtin_popcount(processors());
    if (index >= count) return RAT_ENOENT;
    memset(out, 0, sizeof *out);
    out->index = out->apic_id = index;
    out->count = out->count_online = count;
    out->online = out->joined = 1;
    return 0;
}

/* SYS_VM: Linux's mappings come with their first use, too. */
static int64_t vm(uint64_t op, uint64_t at, uint64_t len, uint64_t arg)
{
    uint64_t prot = arg & ~(uint64_t)RAT_VM_REPLACE;
    if (!len || len > RAT_VM_MAX || at & 4095) return RAT_EINVAL;
    if (op == RAT_VM_DISCARD) return SC(SYS_madvise, at, len, MADV_DONTNEED) ? RAT_EFAULT : 0;
    if ((op != RAT_VM_RESERVE && op != RAT_VM_PROTECT) || prot & ~7ull) return RAT_EINVAL;
    if (prot & RAT_PROT_WRITE && prot & RAT_PROT_EXEC) return RAT_EPERM;
    int p = (prot ? PROT_READ : 0) | (prot & RAT_PROT_WRITE ? PROT_WRITE : 0) |
            (prot & RAT_PROT_EXEC ? PROT_EXEC : 0);
    if (op == RAT_VM_PROTECT) return SC(SYS_mprotect, at, len, p) ? RAT_EINVAL : 0;
    long e = SC(SYS_mmap, at, len, p, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE |
                (!at ? 0 : arg & RAT_VM_REPLACE ? MAP_FIXED : MAP_FIXED_NOREPLACE), -1, 0);
    return e == -EEXIST ? RAT_EEXIST : e < 0 && e > -4096 ? RAT_ENOSPC : e;
}

static int64_t kernel(uint64_t n, uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    struct timespec ts;
    struct req q = { .op = n };
    struct rep r;
    long e;
    switch (n) {
    case SYS_EXIT: drop_kept(); SC(SYS_exit_group, a & 255); return 0;
    case SYS_GETPID: my_conn(); return my_pid;
    case SYS_GETTID: return SC(SYS_gettid);
    case SYS_SLEEP: SC(SYS_nanosleep, ms_ts(&ts, a), 0); return 0;
    case SYS_CLOCK: my_conn(); return now_ns() - start_ns;
    case SYS_GETRANDOM: return SC(SYS_getrandom, a, b, 0) == (long)b ? 0 : RAT_EIO;
    case SYS_MMAP:
        if (!b) return RAT_EINVAL;
        e = SC(SYS_mmap, a, b, PROT_READ | PROT_WRITE,
               MAP_PRIVATE | MAP_ANONYMOUS | (a ? MAP_FIXED : 0), -1, 0);
        return e < 0 && e > -4096 ? RAT_ENOSPC : e;
    case SYS_MUNMAP: return SC(SYS_munmap, a, b) ? RAT_EINVAL : 0;
    case SYS_MPROTECT:
        /* As LeptOS: never writable and executable at once. */
        if ((c & RAT_PROT_WRITE) && (c & RAT_PROT_EXEC)) return RAT_EPERM;
        return SC(SYS_mprotect, a, b, PROT_READ | (c & RAT_PROT_WRITE ? PROT_WRITE : 0) |
                  (c & RAT_PROT_EXEC ? PROT_EXEC : 0)) ? RAT_EINVAL : 0;
    case SYS_VM: return vm(a, b, c, d);
    case SYS_CPUINFO: return cpuinfo(a, (void *)b);
    case SYS_FUTEX_WAIT:
        e = SC(SYS_futex, a, FUTEX_WAIT_PRIVATE, (uint32_t)b, c ? ms_ts(&ts, c) : 0);
        return e == -EAGAIN ? RAT_EAGAIN : e == -ETIMEDOUT ? RAT_ETIMEOUT : e == -EINTR ? RAT_EINTR : 0;
    case SYS_FUTEX_WAKE: return SC(SYS_futex, a, FUTEX_WAKE_PRIVATE, b > 0x7fffffff ? 0x7fffffff : b);
    case SYS_SET_FS_BASE: return SC(SYS_arch_prctl, 0x1002, a) ? RAT_EINVAL : 0;
    case SYS_THREAD_CREATE:
        e = clone_thread(CLONE_VM | CLONE_FS | CLONE_FILES | CLONE_SIGHAND | CLONE_THREAD |
                         CLONE_SYSVSEM | CLONE_SETTLS, (void *)b, 0, 0, d, (void *)a, (void *)c);
        return e < 0 ? RAT_ENOSPC : e;
    case SYS_THREAD_EXIT: drop_conn(); thread_gone((void *)b); return 0;

    /* Signals: SIGTERM and SIGINT, for a program that waits for them. */
    case SYS_SIGACTION: case SYS_SIGPROCMASK: return 0;
    case SYS_SIGALTSTACK:                   /* no handler ever runs: none */
        if (b) { uint64_t *old = (void *)b; old[0] = old[1] = 0; old[2] = 2; /* RAT_SS_DISABLE */ }
        return 0;
    case SYS_SIGPENDING: return term_pending ? 1ull << 15 | 1ull << 14 : 0;
    case SYS_SIGWAIT:
        for (uint64_t end = now_ns() + (c > 1000000 ? 1ull << 62 : c * 1000000);;) {
            if (__sync_bool_compare_and_swap(&term_pending, 1, 0)) return 15;
            uint64_t t = now_ns();
            if (t >= end) return RAT_EAGAIN;
            t = (end - t) / 1000000 + 1;
            SC(SYS_futex, &term_pending, FUTEX_WAIT_PRIVATE, 0, ms_ts(&ts, t));
        }
    case SYS_FORK: case SYS_EXEC: case SYS_ITIMER: case SYS_PROCSTAT: return RAT_EPERM;

    /* The rest: simkernel's. */
    case SYS_LOOKUP:
        if (strcmp((char *)a, NET_NAME) == 0) return NETD_PID;
        /* fall through */
    case SYS_REGISTER:
        q.len = strlen((char *)a);
        return ask(my_conn(), &q, (void *)a, NULL, 0, NULL);
    case SYS_SEND:
        q.a[0] = a; q.len = 64;
        return ask(my_conn(), &q, (void *)b, NULL, 0, NULL);
    case SYS_RECEIVE: {
        q.a[0] = b;
        int64_t from = ask(my_conn(), &q, NULL, (void *)a, 64, NULL);
        if (trace && from > 0) {
            say("got "); sayx(((uint64_t *)a)[1]); say(" "); sayx(((uint64_t *)a)[2]); say(" "); sayx(((uint64_t *)a)[3]); say("\n");
        }
        return from;
    }
    case SYS_CALL: {
        struct rat_call *k = (void *)b;
        if (a == NETD_PID) {
            const struct net_request *nq = (void *)k->request;
            struct net_reply *nr = (void *)k->reply;
            int64_t len = net_call(nq, nr, k->reply_len);
            if (trace) {
                say("net op "); sayx(nq->op); say(" handle "); sayx(nq->handle); say(" flags "); sayx(nq->flags);
                say(" -> "); sayx(nr->status); say(" "); sayx(*(uint64_t *)nr->data); say("\n");
            }
            return len;
        }
        q.a[0] = a; q.a[1] = k->reply_len; q.len = k->request_len;
        return ask(my_conn(), &q, (void *)k->request, (void *)k->reply, k->reply_len, NULL);
    }
    case SYS_ACCEPT: {
        struct rat_accept *k = (void *)a;
        q.a[0] = k->buffer_len; q.a[1] = k->flags; q.a[2] = k->timeout_ms;
        int64_t from = ask(my_conn(), &q, NULL, (void *)k->buffer, k->buffer_len, &r);
        if (from >= 0) {
            k->request_len = r.r[0]; k->client_uid = (uint32_t)r.r[1]; k->client_gid = r.r[1] >> 32;
            if (k->flags & RAT_ACCEPT_TID) k->client_tid = r.r[2];
        }
        return from;
    }
    case SYS_REPLY: {
        struct rat_reply *k = (void *)b;
        q.a[0] = a; q.len = k->len;
        return ask(my_conn(), &q, (void *)k->buffer, NULL, 0, NULL);
    }
    case SYS_SHM_CREATE: {
        char name[128] = "";
        struct rat_shm *s = (void *)b;
        q.a[0] = a;
        int64_t id = ask(my_conn(), &q, NULL, name, 127, &r);
        if (id < 0) return id;
        int64_t at = map_shm(name, id, r.r[0], 0);
        if (at < 0) return at;
        *s = (struct rat_shm){ id, at, r.r[0] };
        return 0;
    }
    case SYS_SHM_GRANT: {
        struct rat_shm_grant *g = (void *)a;
        q.a[0] = g->id; q.a[1] = g->pid; q.a[2] = g->read_only;
        return ask(my_conn(), &q, NULL, NULL, 0, NULL);
    }
    case SYS_SHM_MAP: {
        char name[128] = "";
        q.a[0] = a;
        int64_t id = ask(my_conn(), &q, NULL, name, 127, &r);
        if (id < 0) return id;
        int64_t at = map_shm(name, id, r.r[0], r.r[1] != 0);
        if (at > 0 && b) *(struct rat_shm *)b = (struct rat_shm){ id, at, r.r[0] };
        return at;
    }
    case SYS_SHM_UNMAP:
        for (int i = 0; i < 256; i++)
            if (shms[i].addr == a && a) {
                SC(SYS_munmap, a, shms[i].size);
                q.a[0] = shms[i].id;
                if (!shms[i].id) SC(SYS_unlink, shms[i].path);
                shms[i].addr = 0;
                if (!q.a[0]) return 0;
                return ask(my_conn(), &q, NULL, NULL, 0, NULL);
            }
        return RAT_EINVAL;
    case SYS_GETIDS: {
        q.op = SYS_GETCRED;
        int64_t v = ask(my_conn(), &q, NULL, NULL, 0, NULL);
        if (v < 0) return v;
        uint32_t *ids = (void *)a;
        ids[0] = ids[1] = ids[2] = (uint32_t)v;
        ids[3] = ids[4] = ids[5] = v >> 32;
        return 0;
    }
    case SYS_WRITE: return SC(SYS_write, 2, a, b);
    case SYS_SPAWN: return spawn((void *)a);
    case SYS_SIGSEND:                   /* another's end, no other signal */
        if (b != 9) return b ? RAT_EINVAL : 0;
        q.op = SYS_KILL; q.a[0] = a;
        return ask(my_conn(), &q, NULL, NULL, 0, NULL);
    case SYS_PROCCTL:                       /* sessions and groups: as if */
        if (a == RAT_PROC_GETAFFINITY) return (1ull << __builtin_popcount(processors())) - 1;
        if (a == RAT_PROC_GETPATH) { *(char *)c = 0; return 0; }    /* none given */
        if (a != RAT_PROC_GETPPID) return 0;
        my_conn();
        q.op = SYS_PARENT; q.a[0] = b ? b : my_pid;
        return ask(my_conn(), &q, NULL, NULL, 0, NULL);
    case SYS_WAIT: case SYS_RESUME: case SYS_DETACH:
    case SYS_WATCH: case SYS_GETCRED: case SYS_KILL: case SYS_PARENT:
        q.a[0] = a; q.a[1] = b; q.a[2] = c;
        return ask(my_conn(), &q, NULL, NULL, 0, NULL);
    default:
        say("leptrun: no such kernel call here: "); sayx(n); say("\n");
        return RAT_EINVAL;
    }
}

static struct lib { char name[64]; uint64_t base, lo, hi; } libs[32];
static int nlibs;

static void where(uint64_t ip)
{
    sayx(ip);
    for (int i = 0; i < nlibs; i++)
        if (ip >= libs[i].lo && ip < libs[i].hi) {
            say(" = "); say(libs[i].name); say(" + "); sayx(ip - libs[i].base);
        }
    say("\n");
}
static void on_sys(int sig, siginfo_t *si, void *u)
{
    greg_t *g = ((ucontext_t *)u)->uc_mcontext.gregs;
    uint64_t n = (uint32_t)g[REG_RAX], a = g[REG_RDI], b = g[REG_RSI];
    int64_t v = kernel(n, a, b, g[REG_RDX], g[REG_RCX]);
    if (trace) { say("call "); sayx(n); say(" "); sayx(a); say(" "); sayx(b); say(" -> "); sayx(v); say("\n"); }
    g[REG_RAX] = v;
}
static void on_crash(int sig, siginfo_t *si, void *u)
{
    greg_t *g = ((ucontext_t *)u)->uc_mcontext.gregs;
    say("leptrun: crashed, signal "); sayx(sig); say(" address "); sayx((uint64_t)si->si_addr);
    say("\n  at "); where(g[REG_RIP]);
    uint64_t *sp = (uint64_t *)g[REG_RSP];
    long pid = SC(SYS_getpid);
    for (int i = 0, k = 0; i < 400 && k < 14; i++) {
        uint64_t v = 0;
        struct iovec to = { &v, 8 }, from = { sp + i, 8 };
        if (SC(SYS_process_vm_readv, pid, &to, 1, &from, 1, 0) != 8) break;
        for (int j = 0; j < nlibs; j++)
            if (v >= libs[j].lo && v < libs[j].hi) { say("  .. "); where(v); k++; break; }
    }
    SC(SYS_exit_group, 139);
}
static void on_term(int sig)
{
    term_pending = 1;
    SC(SYS_futex, &term_pending, FUTEX_WAKE_PRIVATE, 100);
}

/* ---- The loader: what ld.so does --------------------------------------- */

struct mod {
    uint64_t base;
    const Elf64_Sym *sym;
    const char *str;
    uint32_t nsym;
    const Elf64_Rela *rela, *jmprel;
    size_t nrela, njmprel;
    uint64_t *init;
    size_t ninit;
    uint64_t tls_image, tls_filesz, tls_memsz, tls_align, tls_off;
    uint64_t entry;
} mods[32];
static uint64_t tls_total;

static void *tls_new(void)
{
    size_t size = (tls_total + 4095 + 8192) & ~4095ull;
    char *m = (char *)SC(SYS_mmap, 0, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    uint64_t *tcb = (uint64_t *)(m + size - 4096);
    for (int i = 0; i < nlibs; i++)
        if (mods[i].tls_memsz)
            memcpy((char *)tcb - mods[i].tls_off, (void *)mods[i].tls_image, mods[i].tls_filesz);
    tcb[0] = (uint64_t)tcb;
    tcb[2] = size;
    tcb[5] = 0x5bd1e995a7c3f100;            /* fs:0x28, the stack protector */
    return tcb;
}
static void tls_free(void *p)
{
    uint64_t size = ((uint64_t *)p)[2];
    SC(SYS_munmap, (char *)p + 4096 - size, size);
}
struct tls_index { uint64_t module, offset; };
static void *tls_get_addr(struct tls_index *t)
{
    char *tp;
    __asm__("mov %%fs:0, %0" : "=r"(tp));
    return tp - mods[t->module - 1].tls_off + t->offset;
}
/* dlopen of what the program has already, and dlsym in that library. */
static const Elf64_Sym *lookup(const char *name, int from, struct mod **where_);
static void *no_error(const char *name) { (void)name; return NULL; }
static void *have_dlopen(const char *name)
{
    size_t n = strlen(name);
    for (int i = 0; i < nlibs; i++)
        if (!strncmp(libs[i].name, name, n) && (!libs[i].name[n] || libs[i].name[n] == '.')) return &mods[i];
    return NULL;
}
static void *have_dlsym(void *lib, const char *name)
{
    struct mod *w;
    const Elf64_Sym *s = lookup(name, lib ? (int)((struct mod *)lib - mods) : 0, &w);
    return s ? (void *)(w->base + s->st_value) : NULL;
}
static struct { uint32_t magic, version; void *f[8]; } api = {
    0x4c44534f, 2, { have_dlopen, have_dlsym, no_error, tls_new, tls_free } };

static int load(const char *path, const char *name)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) { fprintf(stderr, "leptrun: cannot open %s\n", path); exit(125); }
    off_t size = lseek(fd, 0, SEEK_END);
    char *f = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
    Elf64_Ehdr *eh = (void *)f;
    Elf64_Phdr *ph = (void *)(f + eh->e_phoff);
    if (size < 64 || memcmp(f, ELFMAG, 4)) { fprintf(stderr, "leptrun: %s is not a program\n", path); exit(125); }
    uint64_t lo = ~0ull, hi = 0;
    for (int i = 0; i < eh->e_phnum; i++)
        if (ph[i].p_type == PT_LOAD) {
            if (ph[i].p_vaddr < lo) lo = ph[i].p_vaddr & ~4095ull;
            if (ph[i].p_vaddr + ph[i].p_memsz > hi) hi = ph[i].p_vaddr + ph[i].p_memsz;
        }
    int dyn = eh->e_type == ET_DYN;
    char *at = mmap(dyn ? NULL : (void *)lo, hi - lo, PROT_READ | PROT_WRITE | PROT_EXEC,
                    MAP_PRIVATE | MAP_ANONYMOUS | (dyn ? 0 : MAP_FIXED), -1, 0);
    if (at == MAP_FAILED) { perror("leptrun: mmap"); exit(125); }
    struct mod *m = &mods[nlibs];
    m->base = dyn ? (uint64_t)at : 0;
    m->entry = m->base + eh->e_entry;
    snprintf(libs[nlibs].name, 64, "%s", name);
    libs[nlibs].base = m->base; libs[nlibs].lo = (uint64_t)at; libs[nlibs].hi = (uint64_t)at + hi - lo;
    Elf64_Dyn *d = NULL;
    for (int i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type == PT_LOAD)
            memcpy((void *)(m->base + ph[i].p_vaddr), f + ph[i].p_offset, ph[i].p_filesz);
        if (ph[i].p_type == PT_DYNAMIC) d = (void *)(m->base + ph[i].p_vaddr);
        if (ph[i].p_type == PT_TLS) {
            m->tls_image = m->base + ph[i].p_vaddr;
            m->tls_filesz = ph[i].p_filesz; m->tls_memsz = ph[i].p_memsz;
            m->tls_align = ph[i].p_align ? ph[i].p_align : 1;
        }
    }
    munmap(f, size);
    close(fd);
    for (Elf64_Dyn *e = d; e && e->d_tag; e++) {
        uint64_t p = m->base + e->d_un.d_ptr;
        switch (e->d_tag) {
        case DT_SYMTAB: m->sym = (void *)p; break;
        case DT_STRTAB: m->str = (void *)p; break;
        case DT_HASH: m->nsym = ((uint32_t *)p)[1]; break;
        case DT_RELA: m->rela = (void *)p; break;
        case DT_RELASZ: m->nrela = e->d_un.d_val / sizeof(Elf64_Rela); break;
        case DT_JMPREL: m->jmprel = (void *)p; break;
        case DT_PLTRELSZ: m->njmprel = e->d_un.d_val / sizeof(Elf64_Rela); break;
        case DT_INIT_ARRAY: m->init = (void *)p; break;
        case DT_INIT_ARRAYSZ: m->ninit = e->d_un.d_val / 8; break;
        }
    }
    int me = nlibs++;
    if (m->tls_memsz) {
        tls_total += m->tls_memsz;
        tls_total = (tls_total + m->tls_align - 1) / m->tls_align * m->tls_align;
        m->tls_off = tls_total;
    }
    return me;
}
static void needed(int i)       /* breadth first: called for each in turn */
{
    struct mod *m = &mods[i];
    /* the dynamic section again, for DT_NEEDED: from the program headers */
    Elf64_Ehdr *eh = (void *)libs[i].lo;
    Elf64_Phdr *ph = (void *)((char *)eh + eh->e_phoff);
    for (int k = 0; k < eh->e_phnum; k++) {
        if (ph[k].p_type != PT_DYNAMIC) continue;
        for (Elf64_Dyn *e = (void *)(m->base + ph[k].p_vaddr); e->d_tag; e++) {
            if (e->d_tag != DT_NEEDED) continue;
            const char *name = m->str + e->d_un.d_val;
            int have = 0;
            for (int j = 0; j < nlibs; j++) have |= !strcmp(libs[j].name, name);
            if (have) continue;
            char path[512];
            const char *dot = strstr(name, ".so");
            snprintf(path, sizeof path, "%s/%.*s.so", libdir,
                     (int)(dot ? dot - name : (long)strlen(name)), name);
            load(path, name);
        }
    }
}
static const Elf64_Sym *lookup(const char *name, int from, struct mod **where_)
{
    const Elf64_Sym *weak = NULL;
    for (int i = from; i < nlibs; i++)
        for (uint32_t k = 1; k < mods[i].nsym; k++) {
            const Elf64_Sym *s = &mods[i].sym[k];
            if (!s->st_shndx || ELF64_ST_BIND(s->st_info) == STB_LOCAL) continue;
            if (strcmp(mods[i].str + s->st_name, name)) continue;
            *where_ = &mods[i];
            return s;
        }
    return weak;
}
static void relocate(int i)
{
    struct mod *m = &mods[i];
    for (size_t k = 0; k < m->nrela + m->njmprel; k++) {
        const Elf64_Rela *r = k < m->nrela ? &m->rela[k] : &m->jmprel[k - m->nrela];
        uint64_t *at = (void *)(m->base + r->r_offset), v = 0;
        int type = ELF64_R_TYPE(r->r_info), n = ELF64_R_SYM(r->r_info);
        const Elf64_Sym *s = n ? &m->sym[n] : NULL;
        struct mod *w = m;
        if (s) {
            const char *name = m->str + s->st_name;
            if (!strcmp(name, "__tls_get_addr")) v = (uint64_t)tls_get_addr;
            else if (ELF64_ST_BIND(s->st_info) != STB_LOCAL) {
                const Elf64_Sym *d = lookup(name, type == R_X86_64_COPY, &w);
                if (!d && ELF64_ST_BIND(s->st_info) != STB_WEAK) {
                    fprintf(stderr, "leptrun: %s: no symbol %s\n", libs[i].name, name);
                    exit(125);
                }
                s = d;
                v = d ? w->base + d->st_value : 0;
            } else v = m->base + s->st_value;
        }
        switch (type) {
        case R_X86_64_RELATIVE: *at = m->base + r->r_addend; break;
        case R_X86_64_64: *at = v + r->r_addend; break;
        case R_X86_64_GLOB_DAT: case R_X86_64_JUMP_SLOT: *at = v; break;
        case R_X86_64_COPY: memcpy(at, (void *)v, s->st_size); break;
        case R_X86_64_TPOFF64: *at = (s ? s->st_value : 0) + r->r_addend - w->tls_off; break;
        case R_X86_64_DTPMOD64: *at = w - mods + 1; break;
        case R_X86_64_DTPOFF64: *at = (s ? s->st_value : 0) + r->r_addend; break;
        default: fprintf(stderr, "leptrun: relocation type %d in %s\n", type, libs[i].name); exit(125);
        }
    }
}

int main(int argc, char **argv, char **envp)
{
    int uid = 0;
    const char *file = NULL;            /* -x: a child's program, to delete (spawn) */
    if (argc > 1 && !strcmp(argv[1], "-t")) { trace = 1; argv++; argc--; }
    if (argc > 2 && !strcmp(argv[1], "-u")) { uid = atoi(argv[2]); argv += 2; argc -= 2; }
    if (argc < 3) { fprintf(stderr, "usage: leptrun [-t] [-u uid] libdir program [args...]\n"); return 2; }
    if (argc > 5 && !strcmp(argv[1], "-x")) { file = argv[2]; take_kept(file, argv[3]); argv += 3; argc -= 3; }
    libdir = *++argv;
    argc--;
    const char *sock = getenv("LEPTOS_SIM_SOCK");
    if (!sock) { fprintf(stderr, "leptrun: not in the simulator\n"); return 2; }
    sim_addr.sun_family = AF_UNIX;
    snprintf(sim_addr.sun_path, sizeof sim_addr.sun_path, "%s", sock);

    const char *base = strrchr(argv[1], '/');
    load(file ? file : argv[1], base ? base + 1 : argv[1]);
    if (file) unlink(file);
    for (int i = 0; i < nlibs; i++) needed(i);
    for (int i = nlibs - 1; i >= 0; i--) relocate(i);
    my_conn();
    if (uid) {
        struct req q = { .op = SYS_SETCRED, .a = { uid, 100 } };
        if (ask(my_conn(), &q, NULL, NULL, 0, NULL) < 0) fatal("cannot become that user");
        setenv("HOME", uid == 1000 ? "/home/jack" : "/tmp", 1);
        envp = environ;
    }

    /* The stack a LeptOS program starts with: 16 KiB, with a hole below;
       $LEPTRUN_STACK (KiB) more, for the signal frames, which LeptOS does
       not put there (a frame is up to 3 KiB with AVX-512). */
    size_t stack = 16 + 16;
    char *st = mmap(NULL, stack * 1024 + 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    mprotect(st, 4096, PROT_NONE);
    char *top = st + 4096 + stack * 1024;
    int envc = 0;
    while (envp[envc]) envc++;
    /* argv, NULL, envp, NULL: outside the stack, writable */
    char **v = calloc(argc + envc + 4, sizeof *v);
    int n = 0;
    for (int i = 1; i < argc; i++) v[n++] = argv[i];
    n++;
    for (int i = 0; i < envc; i++) v[n++] = envp[i];

    struct sigaction sa = { .sa_sigaction = on_sys, .sa_flags = SA_SIGINFO | SA_NODEFER | SA_RESTART };
    sigaction(SIGSYS, &sa, NULL);
    static char alt[65536];
    stack_t ss = { .ss_sp = alt, .ss_size = sizeof alt };
    sigaltstack(&ss, NULL);
    sa.sa_sigaction = on_crash; sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigaction(SIGSEGV, &sa, NULL); sigaction(SIGILL, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL); sigaction(SIGFPE, &sa, NULL);
    struct sigaction t = { .sa_handler = on_term, .sa_flags = SA_ONSTACK };
    sigaction(SIGTERM, &t, NULL); sigaction(SIGINT, &t, NULL);
    signal(SIGPIPE, SIG_IGN);

    struct sock_filter f[] = {
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, arch)),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, AUDIT_ARCH_I386, 0, 1),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_TRAP),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
    };
    struct sock_fprog fp = { 4, f };
    prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);
    if (prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &fp)) { perror("leptrun: seccomp"); return 125; }

    /* From here on LeptOS's FS: no glibc that needs its own. */
    SC(SYS_arch_prctl, 0x1002, tls_new());
    for (int i = nlibs - 1; i > 0; i--)
        for (size_t k = 0; k < mods[i].ninit; k++) ((void (*)(void))mods[i].init[k])();
    __asm__ volatile("mov %0, %%rsp\n    xor %%ecx, %%ecx\n    jmp *%1"
                     : : "r"(top), "r"(mods[0].entry), "D"((long)argc - 1), "S"(v), "d"(&api) : "rcx");
    __builtin_unreachable();
}
