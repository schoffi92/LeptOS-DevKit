#pragma once

#include <stdint.h>

/*
 * Protocol of the filesystem server (registered as "fs"). Clients use
 * call(): the request is an fs_request, followed by `length` bytes of data:
 * the bytes to write for FS_WRITE/FS_APPEND, the path for the operations
 * that take one. The reply is an fs_reply, followed for FS_READ by the
 * data. The user library wraps all of this (lib/fs.h).
 *
 * Paths are absolute ("/bin/hello"; the leading / may be left out) and at
 * most FS_PATH_MAX - 1 bytes. "." and ".." work in them. The working
 * directory is the client's business (the POSIX layer makes every path
 * absolute).
 *
 * Permissions (RatFS v5). The server learns who calls from the kernel
 * (accept: uid and gid), never from the request. Every file and directory
 * has an owner, a group and rwx bits for owner, group and others:
 *   file       r: read it      w: change it     (x: run it, checked by
 *                                                 whoever starts programs)
 *   directory  r: list it      w: add or remove names (with x as well)
 *              x: go through it to what it holds (every directory on a path)
 * The sticky bit on a directory (/tmp) lets only an entry's owner, the
 * directory's owner or root remove the entry. Root (uid 0) may do anything.
 *
 * Open handles. Reading, writing and listing go through a handle from
 * FS_OPEN, which checks the permissions once and remembers the rights
 * (read, write) it granted. A handle belongs to the process that opened
 * it: numbers are counted per process (1, 2, 3...), and the server looks
 * a handle up by (caller's pid, number), so another process's handles
 * cannot be named at all. FS_GRANT gives a copy to another process under
 * the same number (a parent to its child, before resuming it). Handles
 * close with FS_CLOSE, or when their process ends. If a file is deleted
 * while open, its handles go stale: they answer RAT_ENOENT.
 *
 * Not every server keeps everything the protocol can carry. RatFS keeps no
 * times (they read 0), has no hard links (nlink is 1, FS_LINK answers
 * RAT_EPERM, FS_UTIMES succeeds without storing anything) and allows names
 * of at most 123 bytes (RAT_ENAMETOOLONG). ext2 keeps all of it.
 */

#define FS_NAME_MAX 256             /* one path component, with its 0: 255
                                       bytes (ext2's limit; RatFS: 123) */
#define FS_PATH_MAX 256             /* = RATFS_PATH_MAX */
#define FS_DATA_MAX 4096            /* bytes per read or write call */
#define FS_HANDLES_PER_PROCESS 64
/* A server's whole table, and how much of it one user's programs may hold:
   nobody but root can use it up for everyone. (Root counts as no user, and
   the last FS_HANDLES_ROOT are root's alone.) */
#define FS_HANDLES          1024
#define FS_HANDLES_PER_USER 640
#define FS_HANDLES_ROOT     128

enum fs_op {
    FS_OPEN     = 1,  /* path, flags, mode -> file = handle, and stat fields */
    FS_READ     = 2,  /* handle (read), offset, length -> data */
    FS_WRITE    = 3,  /* handle (write), offset, data -> bytes written */
    FS_APPEND   = 4,  /* handle (write), data -> bytes written (at the end,
                         in one step) */
    FS_DELETE   = 5,  /* path: a file, or an empty directory */
    FS_LIST     = 6,  /* handle (a directory, read), offset = first entry to
                         look at -> status = that entry's index, its name and
                         stat fields (call again with index + 1; "." and ".."
                         are not listed) */
    FS_TRUNCATE = 7,  /* handle (write), offset = the new size: cut the file
                         there (blocks past it are freed) or extend it with
                         zeros. RatFS cuts only to 0 (RAT_EINVAL for a
                         shorter size that is not 0); ext2 does both. */
    FS_STATFS   = 8,  /* -> file = total blocks, size = free blocks, avail =
                         free blocks a non-root user may take, block_size,
                         files / files_free = inodes, name = "<kind>
                         <device>" when the volume is on a block device
                         ("ext2 part2", "ratfs disk1"; empty for /dev,
                         /proc, a pack); the client sends it to the server
                         that owns a path or a handle, which the server does
                         not look at */
    FS_CHECK    = 9,  /* consistency check -> file = blocks marked used,
                         size = blocks something points to; status RAT_EIO if
                         they differ, or if an inode is not in exactly one
                         directory */
    FS_MKDIR    = 10, /* path, mode -> stat fields */
    FS_FSTAT    = 11, /* handle -> stat fields */
    FS_STAT     = 12, /* path -> stat fields */
    FS_CLOSE    = 13, /* handle */
    FS_CHMOD    = 14, /* path, mode: the owner or root */
    FS_CHOWN    = 15, /* path, uid, gid (FS_KEEP: unchanged): root; the owner
                         may only change the group, to its own */
    FS_GRANT    = 16, /* handle, offset = pid: give that process a copy of
                         the handle, with the same number and rights. Only
                         to the caller's own child (sys_parent): RAT_EPERM
                         otherwise */
    FS_RENAME   = 17, /* data = <from><to> (from is `length` bytes, to is the
                         rest), no terminators: move/rename from to to,
                         replacing any file (or empty directory) already
                         there. The replace is atomic: a reader of `to` sees
                         either the old file or the new one, never half of
                         one. */
    FS_SYMLINK  = 18, /* data = <target><linkpath> (target is `length` bytes,
                         linkpath the rest), no terminators: create a symbolic
                         link at linkpath pointing at target (stored verbatim) */
    FS_READLINK = 19, /* path -> data = the link's target, status = its length
                         (no trailing 0); the final link is not followed */
    FS_LSTAT    = 20, /* path -> stat fields, without following a final link */
    FS_LINK     = 21, /* data = <existing><newpath> (as FS_RENAME): a hard
                         link, a second name for the same file (not for a
                         directory); both on this server (RAT_EXDEV) */
    FS_UTIMES   = 22, /* data = <path><u64 atime><u64 mtime> (path is
                         `length` bytes; `length` 0: the file open as handle
                         `file`): set the times, in seconds since 1970, or
                         FS_TIME_NOW / FS_TIME_OMIT. The owner or root;
                         anyone with write access may set both to now. */
    FS_SHUTDOWN = 23, /* root only: stop serving. The server refuses with
                         RAT_EBUSY while another process has a file open on
                         it, or if it is the root filesystem; otherwise it
                         writes out everything, marks the volume clean,
                         removes its mount, answers 0, gives up its claim on
                         the device and ends (disks unmount). */
    FS_MKFIFO   = 24, /* path, mode -> stat fields: a named pipe (FIFO).
                         Opening it opens nothing here: the client meets
                         the other end at the pty service (rat/pty.h,
                         PTY_FIFO). RatFS and ext2; others: RAT_EINVAL */
};

#define FS_TIME_NOW  0xFFFFFFFFFFFFFFFFull     /* FS_UTIMES: the current time */
#define FS_TIME_OMIT 0xFFFFFFFFFFFFFFFEull     /* FS_UTIMES: leave it as it is */

/* FS_OPEN flags. */
#define FS_CREATE 1                 /* create the file if it is missing */
#define FS_EXCL   2                 /* with FS_CREATE: fail if it exists */
#define FS_READ_ACCESS  4           /* the handle may read (or list) */
#define FS_WRITE_ACCESS 8           /* the handle may write */

#define FS_KEEP 0xFFFFFFFFu         /* FS_CHOWN: leave this id as it is */

enum fs_type { FS_TYPE_FILE = 1, FS_TYPE_DIR = 2, FS_TYPE_SYMLINK = 3, FS_TYPE_FIFO = 4 };
    /* = RATFS_FILE, RATFS_DIR, RATFS_SYMLINK, RATFS_FIFO */

struct fs_request {
    uint32_t op;
    uint32_t flags;
    uint32_t file;                  /* a handle */
    uint32_t length;
    uint64_t offset;
    uint32_t mode;                  /* FS_OPEN (creating), FS_MKDIR, FS_CHMOD */
    uint32_t uid, gid;              /* FS_CHOWN */
    uint32_t reserved;
};

struct fs_reply {
    int64_t status;                 /* >= 0 on success (bytes for read/write) */
    uint64_t size;                  /* stat: bytes; FS_STATFS: free blocks */
    uint32_t file;                  /* FS_OPEN: the handle */
    uint32_t type;                  /* enum fs_type */
    uint32_t block_size;            /* FS_STATFS (and stat: the I/O size) */
    uint32_t inode;                 /* stat fields: the file's number, */
    uint32_t mode;                  /* its RATFS_MODE_* bits, */
    uint32_t uid, gid;              /* owner and group (and size, type), */
    uint32_t nlink;                 /* how many names it has, */
    uint64_t atime, mtime, ctime;   /* and its times (seconds since 1970;
                                       0: not known. RatFS and FAT
                                       keep mtime, and give it for all) */
    uint64_t avail;                 /* FS_STATFS: free blocks for non-root */
    uint32_t files, files_free;     /* FS_STATFS: inodes, free inodes */
    char name[FS_NAME_MAX];         /* FS_LIST */
};
