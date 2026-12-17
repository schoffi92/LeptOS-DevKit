/* sys/prctl.h - process and thread settings, Linux's prctl().
 *
 * newlib keeps __linux__ defined (tools/build-newlib.sh), so code written
 * for Linux takes its Linux path here; dav1d names its threads this way.
 * Two operations, on the calling thread's name (pthread_setname_np, at
 * most 15 characters, posix/thread.c); anything else fails with EINVAL.
 */
#ifndef _SYS_PRCTL_H
#define _SYS_PRCTL_H

#ifdef __cplusplus
extern "C" {
#endif

#define PR_SET_NAME 15      /* arg2: const char *, cut to 15 characters */
#define PR_GET_NAME 16      /* arg2: char[16] */

int prctl(int option, ...);

#ifdef __cplusplus
}
#endif

#endif
