
/*
 * <limits.h>: the compiler's and newlib's, plus the minimums POSIX.1-1990
 * (IEEE 1003.1, 2.8.2, Table 2-3) says every system's <limits.h> has. These
 * are the standard's fixed values, the least a portable program may count
 * on, not LeptOS's own limits (sysconf and pathconf give those).
 */

#include_next <limits.h>

/* No #pragma once: libc++'s <limits.h> includes the next <limits.h> twice,
   and only the second time reaches gcc's, with CHAR_BIT and the rest. */
#ifndef _LEPTOS_LIMITS_H
#define _LEPTOS_LIMITS_H

#ifndef _POSIX_ARG_MAX
#define _POSIX_ARG_MAX      4096    /* bytes of exec's arguments and environment */
#endif
#ifndef _POSIX_CHILD_MAX
#define _POSIX_CHILD_MAX    6       /* processes per real user ID */
#endif
#ifndef _POSIX_LINK_MAX
#define _POSIX_LINK_MAX     8       /* links to one file */
#endif
#ifndef _POSIX_MAX_CANON
#define _POSIX_MAX_CANON    255     /* bytes in a terminal's input line */
#endif
#ifndef _POSIX_MAX_INPUT
#define _POSIX_MAX_INPUT    255     /* bytes a terminal's input queue holds */
#endif
#ifndef _POSIX_NAME_MAX
#define _POSIX_NAME_MAX     14      /* bytes in a file name */
#endif
#ifndef _POSIX_NGROUPS_MAX
#define _POSIX_NGROUPS_MAX  0       /* supplementary group IDs */
#endif
#ifndef _POSIX_OPEN_MAX
#define _POSIX_OPEN_MAX     16      /* files one process has open */
#endif
#ifndef _POSIX_PATH_MAX
#define _POSIX_PATH_MAX     255     /* bytes in a path */
#endif
#ifndef _POSIX_PIPE_BUF
#define _POSIX_PIPE_BUF     512     /* bytes written to a pipe at once */
#endif
#ifndef _POSIX_SSIZE_MAX
#define _POSIX_SSIZE_MAX    32767   /* the least ssize_t's largest value may be */
#endif
#ifndef _POSIX_STREAM_MAX
#define _POSIX_STREAM_MAX   8       /* streams one process has open */
#endif
#ifndef _POSIX_TZNAME_MAX
#define _POSIX_TZNAME_MAX   3       /* bytes in a time zone's name */
#endif

#endif /* _LEPTOS_LIMITS_H */
