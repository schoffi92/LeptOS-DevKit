/* envlock.h -- header file for env routines.  */

#ifndef _INCLUDE_ENVLOCK_H_
#define _INCLUDE_ENVLOCK_H_

#include <_ansi.h>
#include <sys/reent.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ENV_LOCK __env_lock(reent_ptr)
#define ENV_UNLOCK __env_unlock(reent_ptr)

void __env_lock (struct _reent *reent);
void __env_unlock (struct _reent *reent);

#ifdef __cplusplus
}
#endif
#endif /* _INCLUDE_ENVLOCK_H_ */
