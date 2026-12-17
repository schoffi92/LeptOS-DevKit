#pragma once

/*
 * <signal.h>: newlib's, plus the sigaction() flags it leaves out for a
 * system it does not know (it has only SA_NOCLDSTOP).
 *
 * Signals on LeptOS are newlib's, inside one process: signal() sets a
 * handler, raise() (or kill() of oneself) runs it at once, in the thread
 * that raised it. Nothing arrives from outside, so nothing is ever
 * interrupted: SA_RESTART is what always happens, and sa_mask has nothing
 * to hold back. sigaction() (posix/syscalls.c) keeps a handler set unless
 * SA_RESETHAND is given (newlib's own raise() would reset it). There is
 * no SA_SIGINFO: newlib's struct sigaction has no sa_sigaction.
 */

#include_next <signal.h>

#ifndef SA_RESTART
#define SA_RESTART   0x10000000     /* (the values are Linux's) */
#endif
#ifndef SA_NODEFER
#define SA_NODEFER   0x40000000
#endif
#ifndef SA_RESETHAND
#define SA_RESETHAND ((int)0x80000000)
#endif
