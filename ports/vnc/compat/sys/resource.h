/* sys/resource.h - LeptOS's has no getrlimit. LibVNCServer asks how many
   descriptors it may have: 32. */
#pragma once
#include_next <sys/resource.h>
#define RLIMIT_NOFILE 7
struct rlimit { unsigned long rlim_cur, rlim_max; };
static inline int getrlimit(int what, struct rlimit *r)
{
    (void)what;
    r->rlim_cur = r->rlim_max = 32;
    return 0;
}
