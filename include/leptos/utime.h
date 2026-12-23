/*
 * <utime.h>: newlib's (struct utimbuf), plus utime itself, which newlib
 * leaves to the system (posix/syscalls.c), and time_t, which POSIX says
 * <utime.h> defines.
 */
#ifndef LEPTOS_UTIME_H
#define LEPTOS_UTIME_H

#include <sys/types.h>    /* time_t: newlib's sys/utime.h uses it without */
#include_next <utime.h>

#ifdef __cplusplus
extern "C" {
#endif

int utime(const char *__path, const struct utimbuf *__times);

#ifdef __cplusplus
}
#endif

#endif
