/* LeptOS's <sys/statvfs.h> does not say that its functions are C. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
#include_next <sys/statvfs.h>
#ifdef __cplusplus
}
#endif
