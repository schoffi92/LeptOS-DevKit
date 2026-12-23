/* host_syscalls.c - LeptOS's system calls, as libuv's LeptOS code uses
 * them, for running that code on Linux (run_host_tests.sh). Only what
 * leptos.c, process.c and core.c ask for.
 */
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <sys/sysinfo.h>
#include <time.h>
#include <unistd.h>

#include <rat/abi.h>

long uv__leptos_syscall(long n, long a, long b) {
  struct rat_procstat* st;
  struct sysinfo si;
  struct timespec ts;

  (void) b;
  switch (n) {
  case SYS_KILL:              /* end it, whatever the signal */
    if (kill((pid_t) a, SIGKILL) == 0)
      return 0;
    return errno == EPERM ? RAT_EPERM : RAT_ENOPROC;

  case SYS_PARENT:            /* is it there? */
    if (kill((pid_t) a, 0) == 0 || errno == EPERM)
      return 1;
    return RAT_ENOPROC;

  case SYS_PROCSTAT:
    st = (struct rat_procstat*) a;
    if (sysinfo(&si))
      return RAT_EINVAL;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    st->count = 0;
    st->total = 0;
    st->uptime_ns = (uint64_t) ts.tv_sec * 1000000000u + ts.tv_nsec;
    st->mem_total_kib = (uint64_t) si.totalram * si.mem_unit / 1024;
    st->mem_free_kib = (uint64_t) si.freeram * si.mem_unit / 1024;
    st->tick_hz = 100;
    st->ticks = st->uptime_ns / 10000000u;
    st->idle_ticks = st->ticks / 2;
    return 0;

  case SYS_LOOKUP:            /* no netd here */
    return RAT_ENOENT;

  default:
    return RAT_EINVAL;
  }
}
