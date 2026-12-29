#pragma once

/*
 * <signal.h>: newlib's, with LeptOS's own struct sigaction, siginfo_t
 * and signal sets (docs/signals.md).
 *
 * Signals are the kernel's (rat/signal.h): kill() reaches other
 * processes, a handler may interrupt a waiting call (EINTR, or a retry
 * with SA_RESTART), and a blocked signal waits. The numbers are newlib's.
 *
 * newlib's struct sigaction has no sa_sigaction and its siginfo_t no
 * si_pid; its sigaddset() macros shift an int by the signal number. So
 * its names are moved aside while its header is read, and the real ones
 * follow. A set holds signal n in bit n - 1, as the kernel's do.
 */

#define __LEPT_SIGNAL_INNER
#define sigaction  __newlib_sigaction
#define siginfo_t  __newlib_siginfo_t
#define sigwaitinfo  __newlib_sigwaitinfo
#define sigtimedwait __newlib_sigtimedwait
#include_next <signal.h>
#undef sigaction
#undef siginfo_t
#undef sigwaitinfo
#undef sigtimedwait
#undef __LEPT_SIGNAL_INNER

#undef sigaddset
#undef sigdelset
#undef sigemptyset
#undef sigfillset
#undef sigismember

#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int si_signo;
    int si_code;            /* SI_USER, SI_KERNEL, SI_TIMER, or a CLD_* */
    int si_errno;
    pid_t si_pid;           /* who sent it; SIGCHLD: the child */
    uid_t si_uid;
    int si_status;          /* SIGCHLD: the exit code or the signal */
    void *si_addr;          /* SIGSEGV, SIGBUS, SIGFPE, SIGILL: where */
#if __POSIX_VISIBLE >= 199309
    union sigval si_value;
#else
    union { int sival_int; void *sival_ptr; } si_value;
#endif
    int si_trapno;          /* the CPU exception */
} siginfo_t;

#ifndef SI_USER
#define SI_USER   1
#define SI_QUEUE  2
#define SI_TIMER  3
#endif
#ifndef SI_KERNEL
#define SI_KERNEL 0x80
#endif

/* SIGCHLD's si_code */
#define CLD_EXITED    1
#define CLD_KILLED    2
#define CLD_DUMPED    3
#define CLD_TRAPPED   4
#define CLD_STOPPED   5
#define CLD_CONTINUED 6

/* SIGFPE's si_code. Only a division by zero (or its overflow, which the
   processor does not tell apart) is told; the others arrive as SI_KERNEL. */
#define FPE_INTDIV 1
#define FPE_INTOVF 2
#define FPE_FLTDIV 3
#define FPE_FLTOVF 4
#define FPE_FLTUND 5
#define FPE_FLTRES 6
#define FPE_FLTINV 7
#define FPE_FLTSUB 8

struct sigaction {
    union {
        void (*__sa_handler)(int);
        void (*__sa_sigaction)(int, siginfo_t *, void *);
    } __sa_u;
    sigset_t sa_mask;
    int sa_flags;
    void (*sa_restorer)(void);  /* unused: the C library has its own */
};
#define sa_handler   __sa_u.__sa_handler
#define sa_sigaction __sa_u.__sa_sigaction

#undef SA_NOCLDSTOP
#undef SA_SIGINFO
#undef SA_ONSTACK
#define SA_NOCLDSTOP 0x0001
#define SA_SIGINFO   0x0002
#define SA_RESTART   0x0004
#define SA_NODEFER   0x0008
#define SA_RESETHAND 0x0010
#define SA_NOCLDWAIT 0x0020
#define SA_ONSTACK   0x0040     /* the handler runs on sigaltstack's stack */

struct timespec;
int sigaction(int sig, const struct sigaction *act, struct sigaction *old);
int sigaddset(sigset_t *set, int sig);
int sigdelset(sigset_t *set, int sig);
int sigemptyset(sigset_t *set);
int sigfillset(sigset_t *set);
int sigismember(const sigset_t *set, int sig);
int siginterrupt(int sig, int flag);
void psiginfo(const siginfo_t *info, const char *message);
/* The calling thread's stack for SA_ONSTACK handlers: with one, a handler
   for SIGSEGV can run after the thread's own stack overflowed. */
int sigaltstack(const stack_t *__restrict ss, stack_t *__restrict old);
/* A signal of set (blocked, as a rule) taken without a handler: the
   calling thread's own first, then its process's. */
int sigwaitinfo(const sigset_t *set, siginfo_t *info);
int sigtimedwait(const sigset_t *set, siginfo_t *info, const struct timespec *timeout);

#ifdef __cplusplus
}
#endif
