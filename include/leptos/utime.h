/*
 * <utime.h>: newlib's (struct utimbuf), plus utime itself, which newlib
 * leaves to the system (posix/syscalls.c).
 */
#ifndef LEPTOS_UTIME_H
#define LEPTOS_UTIME_H

#include_next <utime.h>

int utime(const char *__path, const struct utimbuf *__times);

#endif
