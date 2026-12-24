/* host_syscalls.c - LeptOS's system calls, as libuv's LeptOS code uses
 * them, for running that code on Linux (run_host_tests.sh). Only what
 * leptos.c, process.c and core.c ask for, and the posix_spawn attribute
 * of LeptOS's own that process.c uses.
 */
#include <errno.h>
#include <spawn.h>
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


/* LeptOS: the child acts for uid/gid, and only root may ask. Here, as
 * for an unprivileged process: only one's own ids. */
int posix_spawnattr_setuser_np(posix_spawnattr_t* attr, uid_t uid, gid_t gid) {
  (void) attr;
  return uid == getuid() && gid == getgid() ? 0 : EPERM;
}
