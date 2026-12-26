/*
 * sys/resource.h - LeptOS's (getrusage), and the resource limits it leaves
 * out, for Node's own sources only (node.gyp adds this folder when
 * node_leptos is true). getrlimit and setrlimit are in ../leptos.cc: they
 * tell what LeptOS's limits are, and change none of them.
 */
#ifndef LEPTOS_NODE_SYS_RESOURCE_H
#define LEPTOS_NODE_SYS_RESOURCE_H

#include_next <sys/resource.h>

#ifndef RLIMIT_NOFILE
#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned long long rlim_t;
#define RLIM_INFINITY   (~(rlim_t)0)
#define RLIM_SAVED_CUR  RLIM_INFINITY
#define RLIM_SAVED_MAX  RLIM_INFINITY

struct rlimit {
    rlim_t rlim_cur;
    rlim_t rlim_max;
};

#define RLIMIT_CPU      0
#define RLIMIT_FSIZE    1
#define RLIMIT_DATA     2
#define RLIMIT_STACK    3
#define RLIMIT_CORE     4
#define RLIMIT_RSS      5
#define RLIMIT_NPROC    6
#define RLIMIT_NOFILE   7
#define RLIMIT_MEMLOCK  8
#define RLIMIT_AS       9
#define RLIM_NLIMITS    10

int getrlimit(int resource, struct rlimit *rlim);
int setrlimit(int resource, const struct rlimit *rlim);

#ifdef __cplusplus
}
#endif
#endif /* !RLIMIT_NOFILE */

#endif
