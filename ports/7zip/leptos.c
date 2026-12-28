/* leptos.c - what 7-Zip calls and LeptOS's libc lacks, linked into 7zz.
 *
 * leptos_stat, leptos_lstat: stat with the whole number of a file. LeptOS's
 *   tells only its lower 16 bits, too few to tell files apart (7-Zip stores
 *   two files with one number as links to each other). The file system server
 *   knows all of it: the upper bits, and which volume it is on, go into
 *   st_dev, so that st_dev and st_ino together say which file it is.
 * timespec_get: <time.h> declares it.
 * posix_stack_size: a LeptOS program starts on 16 KiB of stack without it. */
#include <errno.h>
#include <limits.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>
#include <lept/fs.h>

const size_t posix_stack_size = 1024 * 1024;

static int whole(const char *path, struct stat *st, int follow)
{
    struct fs_stat fs;
    char full[2 * PATH_MAX];
    size_t n = 0;
    int e = errno;

    if ((follow ? stat(path, st) : lstat(path, st)) < 0)
        return -1;
    if (*path != '/') {
        if (!getcwd(full, PATH_MAX))
            return errno = e, 0;
        n = strlen(full);
        full[n++] = '/';
    }
    if (strlen(path) < sizeof full - n) {
        strcpy(full + n, path);
        if ((follow ? fs_stat(full, &fs) : fs_lstat(full, &fs)) >= 0)
            st->st_dev = (dev_t)((fs.inode >> 16) ^ (fs.volume * 40503));
    }
    errno = e;
    return 0;
}

int leptos_stat(const char *path, struct stat *st) { return whole(path, st, 1); }
int leptos_lstat(const char *path, struct stat *st) { return whole(path, st, 0); }

int timespec_get(struct timespec *ts, int base)
{
    return base == TIME_UTC && clock_gettime(CLOCK_REALTIME, ts) == 0 ? base : 0;
}
