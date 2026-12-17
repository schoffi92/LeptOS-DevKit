/*
 * sys/_pthreadtypes.h - the pthread types (LeptOS's own, docs/threads.md).
 *
 * newlib's version of this header makes every object a 32-bit number that
 * a threads library would look up somewhere; ours keeps the state in the
 * object itself, so PTHREAD_MUTEX_INITIALIZER and friends need no setup
 * and nothing has to be allocated. <sys/types.h> includes this (as
 * newlib's does), so the names are there wherever POSIX expects them.
 */
#ifndef _SYS__PTHREADTYPES_H_
#define _SYS__PTHREADTYPES_H_

#include <sys/_types.h>

/* A thread: its record in the C library (posix/thread.c). */
typedef struct __pthread *pthread_t;

typedef struct {
    __size_t __stacksize;               /* 0: the default */
    __size_t __guardsize;
    int __detachstate;
    int __scope, __inheritsched, __schedpolicy, __priority;
} pthread_attr_t;

/* A futex word (0 free, 1 taken, 2 taken with sleepers), and for the
   recursive and error-checking kinds the owner and how often it took it. */
typedef struct {
    volatile unsigned int __word;
    int __type;
    void *__owner;
    unsigned int __count;
} pthread_mutex_t;

typedef struct {
    int __type;
    int __pshared;
} pthread_mutexattr_t;

/* A sequence number a waiter sleeps on; signal and broadcast move it. */
typedef struct {
    volatile unsigned int __seq;
    int __clock;                        /* timedwait's clock; 0: CLOCK_REALTIME */
} pthread_cond_t;

typedef struct {
    int __clock;
    int __pshared;
} pthread_condattr_t;

typedef unsigned int pthread_key_t;

typedef struct {
    volatile unsigned int __state;      /* 0 not run, 1 running, 2 done */
} pthread_once_t;

typedef struct {
    pthread_mutex_t __lock;
    pthread_cond_t __readable, __writable;
    unsigned int __readers;             /* holding it to read */
    unsigned int __writer;              /* 1: held to write */
    unsigned int __writers_waiting;
} pthread_rwlock_t;

typedef struct {
    int __pshared;
} pthread_rwlockattr_t;

typedef volatile unsigned int pthread_spinlock_t;

typedef struct {
    pthread_mutex_t __lock;
    pthread_cond_t __done;
    unsigned int __count, __waiting, __round;
} pthread_barrier_t;

typedef struct {
    int __pshared;
} pthread_barrierattr_t;

#endif
