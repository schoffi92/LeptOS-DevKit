/*
 * <sys/stat.h>: newlib's, plus lstat. newlib declares lstat only for a few
 * systems (Cygwin, RTEMS); LeptOS has it (posix/syscalls.c: the link
 * itself, not what it points to).
 */
#ifndef LEPTOS_SYS_STAT_H
#define LEPTOS_SYS_STAT_H

#include_next <sys/stat.h>

#if !defined(__SPU__) && !defined(__rtems__) && !defined(__CYGWIN__)
#ifdef __cplusplus
extern "C" {
#endif

int lstat(const char *__restrict __path, struct stat *__restrict __buf);

#ifdef __cplusplus
}
#endif
#endif

/* Special tv_nsec values for futimens and utimensat: newlib defines them
   only for Cygwin and RTEMS. */
#ifndef UTIME_NOW
#define UTIME_NOW  -2L
#define UTIME_OMIT -1L
#endif

#endif
