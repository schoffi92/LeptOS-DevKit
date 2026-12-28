#pragma once

/* getrandom(): random bytes from the kernel (SYS_GETRANDOM), as on Linux.
   LeptOS's generator never blocks, so the flags change nothing. */

#include <sys/types.h>

#define GRND_NONBLOCK 0x0001
#define GRND_RANDOM   0x0002
#define GRND_INSECURE 0x0004

ssize_t getrandom(void *buf, size_t buflen, unsigned int flags);
int getentropy(void *buf, size_t buflen);
