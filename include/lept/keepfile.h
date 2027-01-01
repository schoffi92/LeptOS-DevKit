/*
 * keepfile.h - saving over a file without losing it, or what it is.
 *
 * The new text is written beside the old file and takes its place when it is
 * complete, so a full disk or a power cut leaves the old one. The file keeps
 * its mode and owner, and a symbolic link stays a link. Header only, plain
 * POSIX calls:
 *
 *   char real[PATH_MAX], part[PATH_MAX];
 *   if (keep_begin(path, real, part) != 0) -> errno says why
 *   ... write `part`; when it fails: unlink(part)
 *   if (keep_end(part, real) != 0) -> errno; `part` is gone, the old file stays
 */
#ifndef KEEPFILE_H
#define KEEPFILE_H

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef PATH_MAX
#define PATH_MAX 1024
#endif

/* Where the new file goes (part), and the file it will replace (real: past
   symbolic links). -1: errno (a folder, a file one may not write). */
static inline int keep_begin(const char *path, char real[PATH_MAX], char part[PATH_MAX])
{
    struct stat st;
    if (stat(path, &st) == 0) {
        if (S_ISDIR(st.st_mode)) {
            errno = EISDIR;
            return -1;
        }
        if (access(path, W_OK) != 0 || !realpath(path, real))
            return -1;
    } else if (errno != ENOENT) {
        return -1;
    } else if (snprintf(real, PATH_MAX, "%s", path) >= PATH_MAX) {
        errno = ENAMETOOLONG;
        return -1;
    }
    if (snprintf(part, PATH_MAX, "%s.part", real) >= PATH_MAX) {
        errno = ENAMETOOLONG;
        return -1;
    }
    return 0;
}

/* The whole of `part` into the file itself: for somebody else's file that we
   may write, which has to stay theirs. */
static inline int keep_copy_into(const char *part, const char *real)
{
    char buf[4096];
    ssize_t n = 0;
    int in = open(part, O_RDONLY), out = in < 0 ? -1 : open(real, O_WRONLY | O_TRUNC), bad = out < 0;
    while (!bad && (n = read(in, buf, sizeof buf)) > 0)
        for (ssize_t at = 0; at < n && !bad;) {
            ssize_t w = write(out, buf + at, (size_t)(n - at));
            if (w > 0) at += w;
            else bad = 1;
        }
    int err = errno;
    if (in >= 0) close(in);
    if (out >= 0 && close(out) != 0 && !bad) {
        bad = 1;
        err = errno;
    }
    errno = err;
    return bad || n < 0 ? -1 : 0;
}

/* The complete `part` takes the place of `real`. */
static inline int keep_end(const char *part, const char *real)
{
    struct stat st, mine;
    int bad;
    if (stat(real, &st) != 0) {
        bad = rename(part, real) != 0;                  /* a new file */
    } else if (!S_ISREG(st.st_mode)) {
        bad = keep_copy_into(part, real) != 0;          /* a FIFO, a device */
        if (!bad) unlink(part);
    } else {
        int theirs = stat(part, &mine) == 0 && (mine.st_uid != st.st_uid || mine.st_gid != st.st_gid) &&
                     chown(part, st.st_uid, st.st_gid) != 0;
        if (theirs && mine.st_uid != st.st_uid) {
            bad = keep_copy_into(part, real) != 0;
            if (!bad) unlink(part);
        } else {
            /* (without its group it must not get that group's rights: none
               of the set-ID bits) */
            chmod(part, st.st_mode & (theirs ? 0777 : 07777));
            bad = rename(part, real) != 0;
        }
    }
    if (bad) {
        int err = errno;
        unlink(part);
        errno = err;
        return -1;
    }
    return 0;
}

#endif
