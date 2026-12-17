#pragma once

/*
 * Directory reading for LeptOS (newlib's own sys/dirent.h only says
 * "#error not supported" on a new system). <dirent.h> includes this file
 * and declares opendir, readdir, rewinddir and closedir (posix/dirent.c).
 */

#include <sys/types.h>

#define DT_UNKNOWN 0
#define DT_DIR     4
#define DT_REG     8

#define RAT_DIRENT_NAME_MAX 256     /* = FS_NAME_MAX: 255 bytes + 0 */

struct dirent {
    ino_t d_ino;                    /* the file's inode number */
    unsigned char d_type;           /* DT_REG or DT_DIR */
    char d_name[RAT_DIRENT_NAME_MAX];
};

typedef struct __rat_dir DIR;
