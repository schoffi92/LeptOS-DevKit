#pragma once

/*
 * <sys/wait.h>: newlib's, plus WCONTINUED. waitpid() (posix/posix.c)
 * reports a child that continued as 0xffff, as Linux does.
 */

#include_next <sys/wait.h>

#ifndef WCONTINUED
#define WCONTINUED 8
#endif
#ifndef WIFCONTINUED
#define WIFCONTINUED(w) ((w) == 0xffff)
#endif
#ifndef WCOREDUMP
#define WCOREDUMP(w) 0
#endif
