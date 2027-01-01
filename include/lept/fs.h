#pragma once

/* Client side of the filesystem server ("fs"). All functions return a
   negative RAT_E* code on failure: RAT_EACCES when the permission bits
   forbid it, RAT_EPERM when only the owner or root may do it. */

#include <stddef.h>
#include <stdint.h>
#include <rat/fs.h>
#include <rat/mount.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Paths are absolute ("/bin/hello"; without the leading / they count from
   the root too). The working directory is the caller's business. */

/* What the server says about a file or directory. */
struct fs_stat {
    uint32_t inode;             /* its number: the same file, the same number */
    uint32_t type;              /* FS_TYPE_FILE or FS_TYPE_DIR */
    uint32_t mode;              /* permission bits (RATFS_MODE_*: 0777, 01000) */
    uint32_t uid, gid;          /* owner and group */
    uint64_t size;
    uint32_t nlink;             /* its names (hard links); 1 on RatFS */
    uint64_t atime, mtime, ctime;   /* seconds since 1970; 0 on RatFS */
    uint64_t volume;            /* the filesystem it is on: its server's pid
                                   (with inode: this file and no other) */
};

/* What fs_statfs says about the filesystem that holds a path. */
struct fs_statfs {
    uint64_t blocks;            /* all of them */
    uint64_t free;              /* free */
    uint64_t avail;             /* free for a user other than root */
    uint32_t block_size;
    uint32_t files, files_free; /* inodes: all, free */
    char kind[8];               /* "ratfs", "ext2"; "" for /dev, /proc, a pack */
    char device[16];            /* the block device it is on (RAT_NAME_MAX), or "" */
};

/* Open a file or directory; returns a handle (a small number that only
   this process can use). flags: FS_READ_ACCESS and/or FS_WRITE_ACCESS,
   FS_CREATE (with `mode` for a new file), FS_EXCL. `st` may be NULL. A
   directory can be opened for reading only (to list it). */
int64_t fs_open(const char *path, uint32_t flags, uint32_t mode, struct fs_stat *st);
int64_t fs_close(uint32_t handle);

/* Give process `pid` a copy of the handle, with the same number. */
int64_t fs_grant(uint32_t handle, uint64_t pid);

/* For RAT_FDS: the process that serves a handle (0: none), and, in the new
   program and before any other call here, the handle as it is to be used
   there. check: the words come from somebody not trusted (a set-ID program's
   caller): only a server that is mounted is taken. */
uint64_t fs_handle_server(uint32_t handle);
int64_t fs_adopt(uint32_t handle, uint64_t server, int check);

int64_t fs_stat(const char *path, struct fs_stat *st);
int64_t fs_fstat(uint32_t handle, struct fs_stat *st);

int64_t fs_mkdir(const char *path, uint32_t mode);   /* returns the inode number */
int64_t fs_mkfifo(const char *path, uint32_t mode);  /* a named pipe -> its inode */
int64_t fs_chmod(const char *path, uint32_t mode);
int64_t fs_chown(const char *path, uint32_t uid, uint32_t gid);    /* FS_KEEP: unchanged */

/* Read/write up to FS_DATA_MAX bytes per call; returns the bytes done. */
int64_t fs_read(uint32_t handle, uint64_t offset, void *buffer, size_t len);
int64_t fs_write(uint32_t handle, uint64_t offset, const void *data, size_t len);
int64_t fs_append(uint32_t handle, const void *data, size_t len);
/* The same, and where the file ends after it (*end; not set on an error). */
int64_t fs_append_end(uint32_t handle, const void *data, size_t len, uint64_t *end);
/* The C library's fork: 1 before it, 0 after it (in the child too). */
void fs_fork_lock(int take);

int64_t fs_truncate(uint32_t handle);     /* size 0, blocks freed */
/* Cut the file at `size`, or extend it with zeros to `size`. RatFS cuts
   only to 0 (RAT_EINVAL for a shorter non-zero size). */
int64_t fs_truncate_to(uint32_t handle, uint64_t size);

/* Sizes and free space of the filesystem that holds `path` (a mount point
   or anything below it). */
int64_t fs_statfs(const char *path, struct fs_statfs *out);
int64_t fs_fstatfs(uint32_t handle, struct fs_statfs *out);   /* the file's filesystem */

/* Ask the filesystem server registered as `server` to stop (FS_SHUTDOWN):
   root only; RAT_EBUSY while files are open on it. Its mount goes too. */
int64_t fs_shutdown(const char *server);

/* Consistency check ("fsck") of the filesystem that holds `path`: blocks
   marked used vs. blocks something points to. Returns 0 if they agree,
   RAT_EIO if not. */
int64_t fs_check(const char *path, uint64_t *used, uint64_t *referenced);
/* Delete a file, or an empty directory (RAT_ENOTEMPTY otherwise). */
int64_t fs_delete(const char *path);

/* Move `from` to `to`, replacing any file (or empty directory) at `to`. The
   replace is atomic: `to` names the old file until the moment it names the
   new one, so a reader never sees a half-written file. Needs write + search
   permission on both directories, not on the file. */
int64_t fs_rename(const char *from, const char *to);

/* Symbolic links (v6). fs_symlink stores `target` verbatim at `linkpath`.
   fs_readlink writes the target to buf (no trailing 0) and returns its length.
   fs_lstat is fs_stat without following a final link. */
int64_t fs_symlink(const char *target, const char *linkpath);
int64_t fs_readlink(const char *path, char *buf, size_t n);
int64_t fs_lstat(const char *path, struct fs_stat *st);

/* A hard link: `newpath` becomes a second name for the file at `existing`.
   Both must be on the same filesystem (RAT_EXDEV); RatFS has none
   (RAT_EPERM). */
int64_t fs_link(const char *existing, const char *newpath);

/* Set a file's access and modification times (seconds since 1970), or
   FS_TIME_NOW / FS_TIME_OMIT for either. RatFS and FAT keep only the
   modification time. */
int64_t fs_utimes(const char *path, uint64_t atime, uint64_t mtime);
int64_t fs_futimes(uint32_t handle, uint64_t atime, uint64_t mtime);

/* Directory listing: the first entry of the directory open as `handle`
   with index >= start. Returns that index (call again with index + 1) or
   RAT_ENOENT at the end. "." and ".." are not listed. `st` may be NULL. */
int64_t fs_list(uint32_t handle, uint64_t start, char name[FS_NAME_MAX], struct fs_stat *st);

/* The mount table (mountd). fs_mount routes the subtree at `at` to the server
   named `server`, replacing any mount already at `at`; fs_umount removes it.
   Both need root (RAT_EPERM otherwise). "/" cannot be unmounted. A change
   becomes visible to a running process at its next path lookup. fs_mount_list
   fills out[0..max) and returns the full entry count. */
int64_t fs_mount(const char *at, const char *server);
int64_t fs_umount(const char *at);
int64_t fs_mount_list(struct mount_entry *out, int max);

#ifdef __cplusplus
}
#endif
