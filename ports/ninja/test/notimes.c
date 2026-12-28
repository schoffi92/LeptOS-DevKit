/* notimes.c - LD_PRELOAD for run_host_tests.sh: files below $NOTIMES have no
 * times, as on LeptOS's RatFS (they read 0), and are truncated only to 0. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int below(const char *path)
{
    const char *top = getenv("NOTIMES");
    char full[PATH_MAX];

    return top && realpath(path, full) && !strncmp(full, top, strlen(top));
}

static void clear(struct stat *st)
{
    memset(&st->st_mtim, 0, sizeof st->st_mtim);
    memset(&st->st_atim, 0, sizeof st->st_atim);
    memset(&st->st_ctim, 0, sizeof st->st_ctim);
}

#define WRAP(name, stat) \
int name(const char *path, struct stat *st) \
{ \
    int (*real)(const char *, struct stat *) = dlsym(RTLD_NEXT, #name); \
    int r = real(path, st); \
    if (r == 0 && below(path)) clear((void *)st); \
    return r; \
}
WRAP(stat, stat)
WRAP(lstat, stat)
WRAP(stat64, stat64)

/* The same, as programs call it with glibc before 2.33. */
#define WRAPX(name, stat) \
int name(int v, const char *path, struct stat *st) \
{ \
    int (*real)(int, const char *, struct stat *) = dlsym(RTLD_NEXT, #name); \
    int r = real(v, path, st); \
    if (r == 0 && below(path)) clear((void *)st); \
    return r; \
}
WRAPX(__xstat, stat)
WRAPX(__lxstat, stat)
WRAPX(__xstat64, stat64)

int truncate(const char *path, off_t n)
{
    int (*real)(const char *, off_t) = dlsym(RTLD_NEXT, "truncate");
    if (n && below(path)) return errno = EINVAL, -1;
    return real(path, n);
}
