/*
 * rat/lock.h - the record lock service (lockd), behind fcntl's F_GETLK,
 * F_SETLK and F_SETLKW (POSIX.1-1990, 6.5.2).
 *
 * A lock covers a range of bytes of one file, [start, end); end
 * LOCK_TO_EOF means "to the end of the file, however long it grows". The
 * file is named by its volume (the pid of the filesystem server that holds
 * it) and its inode. The owner is the calling process: lockd takes the pid
 * from the kernel, never from the request. Read locks of several
 * processes may overlap; a write lock overlaps nobody else's lock. A
 * process's own locks never conflict with each other: setting one over
 * them replaces them for that range.
 *
 * A process's locks go when it ends (lockd watches it) and, for one file,
 * when it asks with LOCK_RELEASE (the C library does, at the close of any
 * of the process's descriptors for the file). A forked child has none:
 * it is another process. exec keeps them: it is the same one.
 */

#ifndef RAT_LOCK_H
#define RAT_LOCK_H

#include <stdint.h>

#define LOCK_SERVICE "lock"

#define LOCK_TO_EOF UINT64_MAX

/* The kinds of lock (the fcntl F_RDLCK, F_WRLCK, F_UNLCK as numbers of
   our own: newlib's are not the protocol's business). */
enum lock_type {
    LOCK_UNLOCK = 0,
    LOCK_READ   = 1,
    LOCK_WRITE  = 2,
};

enum lock_op {
    LOCK_GET     = 1,   /* F_GETLK: the first lock in the way of `type`
                           over the range, or type LOCK_UNLOCK if none */
    LOCK_SET     = 2,   /* F_SETLK: set (or with LOCK_UNLOCK clear) the
                           range at once; in the way: RAT_EAGAIN */
    LOCK_SET_WAIT = 3,  /* F_SETLKW: the same, waiting until nothing is in
                           the way. RAT_EDEADLK if the owner of a lock in
                           the way waits, directly or through others, for
                           one of ours; RAT_EINTR if a signal comes */
    LOCK_RELEASE = 4,   /* all of the caller's locks on the file */
};

struct lock_request {
    uint32_t op;        /* enum lock_op */
    uint32_t type;      /* enum lock_type (not for LOCK_RELEASE) */
    uint64_t volume;    /* the file: its filesystem server's pid ... */
    uint64_t inode;     /* ... and its inode there */
    uint64_t start;     /* the range [start, end) */
    uint64_t end;       /* LOCK_TO_EOF: to the end of the file */
};

struct lock_reply {
    int64_t status;     /* 0 or a RAT_E* code */
    uint32_t type;      /* LOCK_GET: the lock in the way, or LOCK_UNLOCK */
    uint32_t reserved;
    uint64_t pid;       /* LOCK_GET: its owner */
    uint64_t start, end;    /* LOCK_GET: its range */
};

#endif
