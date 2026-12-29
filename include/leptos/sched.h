/*
 * sched.h - scheduling (posix/thread.c).
 *
 * newlib's declares sched_yield only when the platform says it has
 * threads, which its headers do not know about LeptOS. One policy and one
 * priority: the policy calls answer for SCHED_OTHER at 0.
 *
 * With _GNU_SOURCE, as on Linux: which processors a thread may run on
 * (cpu_set_t, sched_setaffinity, sched_getaffinity) and which one it runs
 * on now (sched_getcpu). docs/smp.md.
 */
#ifndef _SCHED_H_
#define _SCHED_H_

#include <sys/types.h>
#include <sys/sched.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

int sched_yield(void);
int sched_get_priority_max(int policy);
int sched_get_priority_min(int policy);
int sched_getparam(pid_t pid, struct sched_param *param);
int sched_setparam(pid_t pid, const struct sched_param *param);
int sched_getscheduler(pid_t pid);
int sched_setscheduler(pid_t pid, int policy, const struct sched_param *param);
int sched_rr_get_interval(pid_t pid, struct timespec *interval);

#if __GNU_VISIBLE
/* A set of processors, a bit each (the kernel knows 32 at most). */
#define CPU_SETSIZE 1024
typedef struct {
    unsigned long __bits[CPU_SETSIZE / (8 * sizeof(unsigned long))];
} cpu_set_t;

#define __CPU_WORD(cpu)   ((cpu) / (8 * sizeof(unsigned long)))
#define __CPU_BIT(cpu)    (1UL << ((cpu) % (8 * sizeof(unsigned long))))
#define CPU_ZERO(set)     __builtin_memset((set), 0, sizeof(cpu_set_t))
#define CPU_SET(cpu, set) ((void)((cpu) < CPU_SETSIZE && \
                           ((set)->__bits[__CPU_WORD(cpu)] |= __CPU_BIT(cpu))))
#define CPU_CLR(cpu, set) ((void)((cpu) < CPU_SETSIZE && \
                           ((set)->__bits[__CPU_WORD(cpu)] &= ~__CPU_BIT(cpu))))
#define CPU_ISSET(cpu, set) ((cpu) < CPU_SETSIZE && \
                             ((set)->__bits[__CPU_WORD(cpu)] & __CPU_BIT(cpu)) != 0)
int __sched_cpucount(size_t size, const cpu_set_t *set);
#define CPU_COUNT(set)    __sched_cpucount(sizeof(cpu_set_t), (set))

/* pid: a thread id (0: the calling thread; a process's pid is its main
   thread's). -1 and errno: ESRCH, EPERM, EINVAL (no running processor in
   the set). */
int sched_setaffinity(pid_t pid, size_t size, const cpu_set_t *set);
int sched_getaffinity(pid_t pid, size_t size, cpu_set_t *set);
int sched_getcpu(void);
#endif

#ifdef __cplusplus
}
#endif

#endif
