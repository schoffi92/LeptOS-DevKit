#pragma once

/*
 * <unistd.h>: newlib's, plus the constants POSIX.1-1990 (IEEE 1003.1,
 * section 2.9) says it announces. newlib sets them only for the systems
 * it knows, and x86_64-elf is none of those.
 *
 * The version says what is complete: it rises as the POSIX.1-1990 phase
 * (docs/posix.md) and later work fill the gaps. An option that is not
 * there stays undefined, which the standard reads as "not supported".
 */

#include_next <unistd.h>

#ifndef _POSIX_VERSION
#define _POSIX_VERSION 199009L
#endif
#define _POSIX_JOB_CONTROL      1       /* process groups, SIGTSTP, fg/bg */
#define _POSIX_CHOWN_RESTRICTED 1       /* only root gives a file away */
#define _POSIX_NO_TRUNC         1       /* a name too long: ENAMETOOLONG */
#define _POSIX_VDISABLE         '\0'    /* a c_cc entry that is off */
#define _POSIX_SAVED_IDS        1       /* saved set-user-ID and set-group-ID */
