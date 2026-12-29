#pragma once

#include <stdint.h>

/*
 * Signals (docs/signals.md): the kernel's side, shared with the C library.
 *
 * The numbers are newlib's (its generic table), so <signal.h> and the
 * kernel agree without translation. A set of signals is a 64-bit mask,
 * bit (n - 1) for signal n.
 */

#define RAT_SIGHUP    1
#define RAT_SIGINT    2
#define RAT_SIGQUIT   3
#define RAT_SIGILL    4
#define RAT_SIGTRAP   5
#define RAT_SIGABRT   6
#define RAT_SIGEMT    7
#define RAT_SIGFPE    8
#define RAT_SIGKILL   9
#define RAT_SIGBUS    10
#define RAT_SIGSEGV   11
#define RAT_SIGSYS    12
#define RAT_SIGPIPE   13
#define RAT_SIGALRM   14
#define RAT_SIGTERM   15
#define RAT_SIGURG    16
#define RAT_SIGSTOP   17
#define RAT_SIGTSTP   18
#define RAT_SIGCONT   19
#define RAT_SIGCHLD   20
#define RAT_SIGTTIN   21
#define RAT_SIGTTOU   22
#define RAT_SIGIO     23
#define RAT_SIGXCPU   24
#define RAT_SIGXFSZ   25
#define RAT_SIGVTALRM 26
#define RAT_SIGPROF   27
#define RAT_SIGWINCH  28
#define RAT_SIGLOST   29
#define RAT_SIGUSR1   30
#define RAT_SIGUSR2   31
#define RAT_NSIG      32        /* signals are 1 .. RAT_NSIG - 1 */

#define RAT_SIGBIT(n) (1ull << ((n) - 1))

/* Handlers: these two values, or a function's address. */
#define RAT_SIG_DFL 0
#define RAT_SIG_IGN 1

/* rat_sigaction.flags (the C library passes newlib's SA_* through). */
#define RAT_SA_NOCLDSTOP 0x0001     /* no SIGCHLD when a child stops or continues */
#define RAT_SA_SIGINFO   0x0002     /* the handler takes (sig, info, context) */
#define RAT_SA_RESTART   0x0004     /* for the C library: retry a call cut off by it */
#define RAT_SA_NODEFER   0x0008     /* the signal is not blocked in its own handler */
#define RAT_SA_RESETHAND 0x0010     /* back to SIG_DFL once caught */
#define RAT_SA_NOCLDWAIT 0x0020     /* SIGCHLD: children need no wait (reaped alone) */
#define RAT_SA_ONSTACK   0x0040     /* the handler runs on the thread's alternate stack */

/* SYS_SIGALTSTACK. The kernel enters an RAT_SA_ONSTACK handler at the top
   of it, unless the thread is on it already. */
struct rat_sigstack {
    uint64_t sp;                /* its lowest address */
    uint64_t size;              /* at least RAT_SIGSTACK_MIN */
    uint64_t flags;             /* RAT_SS_* */
};
#define RAT_SS_ONSTACK 1        /* old: a handler is running on it */
#define RAT_SS_DISABLE 2        /* there is none */
#define RAT_SIGSTACK_MIN 2048

struct rat_sigaction {
    uint64_t handler;           /* RAT_SIG_DFL, RAT_SIG_IGN or a function */
    uint64_t flags;             /* RAT_SA_* */
    uint64_t mask;              /* also blocked while the handler runs */
    uint64_t restorer;          /* where the handler returns to: code that
                                   calls SYS_SIGRETURN (the C library's) */
};

/* sigprocmask's how. */
#define RAT_SIG_BLOCK   0
#define RAT_SIG_UNBLOCK 1
#define RAT_SIG_SETMASK 2

/* rat_siginfo.code */
#define RAT_SI_USER   1         /* kill() from a process: pid, uid */
#define RAT_SI_KERNEL 2         /* the kernel: a CPU fault (addr), a child (pid,
                                   status), the terminal */
#define RAT_SI_TIMER  3         /* alarm or setitimer */

struct rat_siginfo {
    int32_t signo;
    int32_t code;               /* RAT_SI_* */
    uint64_t pid;               /* who sent it; SIGCHLD: the child */
    uint32_t uid;
    int32_t status;             /* SIGCHLD: the child's wait status */
    uint64_t addr;              /* a fault's address (SIGSEGV: CR2) */
    uint64_t trapno;            /* a fault's CPU exception vector */
};

/* The user registers as they were when the signal came; the handler may
   change them (sigreturn puts them back, the segments and the privileged
   flags excepted). */
struct rat_sigregs {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t rip, rflags, rsp;
};

/*
 * What the kernel puts on the user stack to run a handler, from the lowest
 * address up. The handler is entered with rsp at `ret` (as if called from
 * the restorer), rdi = signo, rsi = &info, rdx = &context; its `ret` goes
 * to the restorer, which calls SYS_SIGRETURN with rsp one word above.
 * The FPU/SSE/AVX state follows, 64-byte aligned, `fpu_size` bytes.
 */
struct rat_sigframe {
    uint64_t ret;               /* the restorer */
    struct rat_siginfo info;
    struct rat_sigcontext {
        uint64_t magic;         /* RAT_SIGFRAME_MAGIC */
        uint64_t mask;          /* the thread's blocked set before: put back */
        struct rat_sigregs regs;
        uint64_t fpu;           /* address of the FPU area in the frame */
        uint64_t fpu_size;
    } context;
};

#define RAT_SIGFRAME_MAGIC 0x4c45505453494721ull   /* "!GISTPEL" */

/* SYS_ITIMER: when SIGALRM comes (0: never; the timer is off), and then
   every interval (0: once). In ticks underneath (rounded up). */
struct rat_itimer {
    uint64_t value_us;
    uint64_t interval_us;
};

/* SYS_SIGSEND's sig 0: only check that the process exists and may be
   signalled. */
#define RAT_SIG_TEST 0
