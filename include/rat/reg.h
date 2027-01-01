#pragma once

#include <stdint.h>

/*
 * Protocol of the application registry service ("regd"). regd records which
 * packs (.lapp files) are installed, and is also their lifecycle manager: for
 * each one it starts a packfs and mounts it at /apps/<name>. The table is
 * persisted to /var/lib/pkg/registry, so installs survive a reboot.
 *
 * Any process may read the registry (REG_LIST, REG_LOOKUP, REG_GEN); only root
 * may change it (REG_RECORD, REG_REMOVE). Like mountd, regd keeps a generation
 * counter so a reader can tell when the set of installed apps has changed.
 */

#define REG_MAX         128         /* most packs installed at once (each a mount: rat/mount.h) */
#define REG_NAME_MAX    32
#define REG_VERSION_MAX 16
#define REG_TYPE_MAX    16
#define REG_PATH_MAX    96          /* a mount point or a .lapp path */

enum reg_op {
    REG_LIST   = 1,     /* index -> status = index, entry filled; RAT_ENOENT past end */
    REG_LOOKUP = 2,     /* name  -> entry (status 0), or RAT_ENOENT */
    REG_RECORD = 3,     /* entry -> install or replace (root only) */
    REG_REMOVE = 4,     /* name  -> uninstall (root only) */
    REG_GEN    = 5,     /* -> status = generation */
};

struct reg_entry {
    char name[REG_NAME_MAX];        /* the app's id, e.g. "doom" */
    char version[REG_VERSION_MAX];
    char type[REG_TYPE_MAX];        /* native-app, runtime, theme, ... */
    char mount[REG_PATH_MAX];       /* where it is mounted (/apps/<name>) */
    char pack[REG_PATH_MAX];        /* the .lapp file (/var/lib/pkg/<name>.lapp) */
};

struct reg_request {
    uint32_t op;
    uint32_t index;                 /* REG_LIST */
    char name[REG_NAME_MAX];        /* REG_LOOKUP, REG_REMOVE */
    struct reg_entry entry;         /* REG_RECORD */
};

struct reg_reply {
    int64_t status;
    uint32_t count;                 /* how many packs are installed */
    uint32_t generation;
    struct reg_entry entry;         /* REG_LIST, REG_LOOKUP */
};
