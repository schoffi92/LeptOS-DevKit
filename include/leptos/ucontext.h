#pragma once

/*
 * The third argument of an SA_SIGINFO handler: the registers as they were
 * when the signal came. A handler may change them, and the thread goes on
 * with the new ones (a JIT's handler steps over a faulting load, or goes
 * to another address). The kernel's own layout (rat/signal.h, struct
 * rat_sigcontext) under Linux's names: use the REG_* names, the numbers
 * differ. There is no getcontext, makecontext or swapcontext.
 */

#include <signal.h>
#include <stdint.h>
#include <rat/signal.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    REG_R15, REG_R14, REG_R13, REG_R12, REG_R11, REG_R10, REG_R9, REG_R8,
    REG_RBP, REG_RDI, REG_RSI, REG_RDX, REG_RCX, REG_RBX, REG_RAX,
    REG_RIP, REG_EFL, REG_RSP, NGREG
};
#define NGREG NGREG

typedef long long greg_t;
typedef greg_t gregset_t[NGREG];

typedef struct {
    gregset_t gregs;
    void *fpregs;                   /* the FXSAVE/XSAVE area */
    unsigned long long fpregs_size;
} mcontext_t;

typedef struct ucontext {
    unsigned long long __magic;
    unsigned long long __mask;      /* the signals blocked before, put back:
                                       a sigset_t's bits */
    mcontext_t uc_mcontext;
} ucontext_t;

#ifdef __cplusplus
/* C++ has the struct inside rat_sigframe. */
static_assert(sizeof(ucontext_t) == sizeof(rat_sigframe::rat_sigcontext), "ucontext_t: the kernel's layout");
}
#else
_Static_assert(sizeof(ucontext_t) == sizeof(struct rat_sigcontext), "ucontext_t: the kernel's layout");
#endif
