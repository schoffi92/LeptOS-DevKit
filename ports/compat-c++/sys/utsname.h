/* LeptOS's <sys/utsname.h> does not say that its functions are C. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
#include_next <sys/utsname.h>
#ifdef __cplusplus
}
#endif
