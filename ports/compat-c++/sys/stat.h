/* LeptOS's <sys/stat.h> does not say that its functions are C. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
#include_next <sys/stat.h>
#ifdef __cplusplus
}
#endif
