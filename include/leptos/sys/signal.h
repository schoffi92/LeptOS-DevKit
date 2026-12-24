/*
 * <sys/signal.h>: the same as <signal.h> (LeptOS's struct sigaction and
 * siginfo_t). newlib's own is read through <signal.h>, which defines
 * __LEPT_SIGNAL_INNER while it does. (No #pragma once: this file is read
 * once from outside and once from inside that.)
 */

#ifdef __LEPT_SIGNAL_INNER
#include_next <sys/signal.h>
#else
#include <signal.h>
#endif
