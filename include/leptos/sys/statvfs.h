/*
 * <sys/statvfs.h>: newlib has none. The sizes come from the filesystem
 * server that owns the path (fs_statfs: RatFS, ext2, a pack).
 */
#ifndef LEPTOS_SYS_STATVFS_H
#define LEPTOS_SYS_STATVFS_H

#include <sys/types.h>

struct statvfs {
    unsigned long f_bsize;      /* block size */
    unsigned long f_frsize;     /* the unit of the counts below (= f_bsize) */
    fsblkcnt_t f_blocks;        /* all blocks */
    fsblkcnt_t f_bfree;         /* free blocks */
    fsblkcnt_t f_bavail;        /* free blocks a user other than root may take */
    fsfilcnt_t f_files;         /* inodes */
    fsfilcnt_t f_ffree;         /* free inodes */
    fsfilcnt_t f_favail;        /* free inodes for a user other than root */
    unsigned long f_fsid;       /* the server's mount number; 0 */
    unsigned long f_flag;       /* ST_RDONLY, ST_NOSUID */
    unsigned long f_namemax;    /* the longest name the protocol carries: 255
                                   (RatFS itself stops at 123) */
};

#define ST_RDONLY 1
#define ST_NOSUID 2

#ifdef __cplusplus
extern "C" {
#endif

int statvfs(const char *__restrict __path, struct statvfs *__restrict __buf);
int fstatvfs(int __fd, struct statvfs *__buf);

#ifdef __cplusplus
}
#endif

#endif
