#pragma once

/*
 * The mount service ("mountd").
 *
 * mountd holds the authoritative mount table: which filesystem server owns
 * each subtree of the path space. Any process may read the table -- the fs
 * client library (lib/fs.c) fetches and caches it, then routes each request
 * straight to the owning server. Only root may change it.
 *
 * mountd stores server *names*, not pids: a client resolves each name to a
 * running server with sys_lookup when it builds its own routing table, so the
 * table survives a server restart and needs no pid bookkeeping in mountd.
 */

#include <stdint.h>

#define MOUNT_POINT_MAX 64      /* a mount point, '\0' included ("/", "/dev") */
#define MOUNT_NAME_MAX  16      /* a server's registered name, '\0' included */
#define MOUNT_MAX       192     /* table entries (/, /dev, /proc, /mnt + app packs) */
#define MOUNT_MAX_OLD   64      /* what it was up to LeptOS 2027.1: programs built
                                   then want a reply of at least that many */

enum mount_op {
    MOUNT_LIST = 1,             /* read the whole table (any caller) */
    MOUNT_ADD,                  /* add or replace a mount point (root only) */
    MOUNT_REMOVE,               /* remove a mount point (root only) */
    MOUNT_GEN,                  /* read just the generation (a cheap staleness check) */
};

struct mount_entry {
    char at[MOUNT_POINT_MAX];       /* the mount point, e.g. "/" or "/dev" */
    char server[MOUNT_NAME_MAX];    /* the filesystem server's registered name */
};

struct mount_request {
    uint32_t op;                    /* enum mount_op */
    struct mount_entry entry;       /* ADD: at+server; REMOVE: at; LIST: unused */
};

struct mount_reply {
    int64_t status;                 /* >= 0 ok (LIST: the entry count), else -RAT_E* */
    uint32_t count;                 /* LIST: how many table entries follow */
    uint32_t generation;            /* bumped on every change; LIST and GEN report it */
    struct mount_entry table[MOUNT_MAX];    /* only `count` of them are sent */
};
#define MOUNT_REPLY_SIZE(n) (sizeof(struct mount_reply) - (MOUNT_MAX - (n)) * sizeof(struct mount_entry))
