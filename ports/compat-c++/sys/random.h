/* LeptOS's <sys/random.h> does not say that its functions are C. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
#include_next <sys/random.h>
#ifdef __cplusplus
}
#endif
