/*
 * semaphore.h - POSIX unnamed semaphores (posix/pthread_sync.c).
 *
 * A counter threads of one process wait on; sem_post adds one and wakes a
 * waiter. Only private ones (pshared 0): sem_init with pshared refuses
 * (ENOSYS), and so do the named ones (sem_open).
 */
#ifndef _SEMAPHORE_H
#define _SEMAPHORE_H

#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    volatile unsigned int __value;
    volatile unsigned int __waiters;
} sem_t;

#define SEM_FAILED  ((sem_t *)0)
#define SEM_VALUE_MAX 0x7fffffff

int sem_init(sem_t *s, int pshared, unsigned int value);
int sem_destroy(sem_t *s);
int sem_wait(sem_t *s);
int sem_trywait(sem_t *s);
int sem_timedwait(sem_t *s, const struct timespec *abstime);
int sem_post(sem_t *s);
int sem_getvalue(sem_t *s, int *value);
sem_t *sem_open(const char *name, int flags, ...);
int sem_close(sem_t *s);
int sem_unlink(const char *name);

#ifdef __cplusplus
}
#endif

#endif
