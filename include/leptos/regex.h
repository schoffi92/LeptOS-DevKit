/*
 * <regex.h>: newlib's (lib/regex in libc.so), with <sys/types.h> first:
 * POSIX says <regex.h> defines size_t and regoff_t, and newlib's, from BSD,
 * expects the program to have included <sys/types.h> (off_t) before it.
 */
#ifndef LEPTOS_REGEX_H
#define LEPTOS_REGEX_H

#include <sys/types.h>
#include_next <regex.h>

#endif
