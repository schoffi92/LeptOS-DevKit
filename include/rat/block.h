#pragma once

#include <stdint.h>

/*
 * Protocol of block device drivers (the virtual drive registers as
 * "drive"). Clients use call(): the request is a block_request, followed
 * for BLOCK_WRITE by the data; the reply is a block_reply, followed for
 * BLOCK_READ by the data.
 */

#define BLOCK_SIZE 512
#define BLOCK_MAX_PER_REQUEST 8         /* 4 KiB per call */

enum block_op {
    BLOCK_INFO  = 1,    /* how big is the device? */
    BLOCK_READ  = 2,    /* read `count` blocks starting at `first` */
    BLOCK_WRITE = 3,    /* write `count` blocks starting at `first` */
    BLOCK_CLAIM = 4,    /* become the device's only writer (see below) */
    BLOCK_RELEASE = 5,  /* stop being it (the claim's owner only) */
};

/*
 * BLOCK_CLAIM: the first process to claim a device is its only writer
 * until it ends: BLOCK_WRITE from anyone else gets RAT_EBUSY, and so does
 * a second claim. Reading stays open to all. A filesystem server claims
 * the device it serves, and a checker claims the device it repairs, so a
 * repair cannot run under a live server (docs/fsck.md). diskpart keeps
 * claims for its partitions, ahcid for its whole disk (the installer
 * claims it while it lays the disk out); a driver that does not answers
 * RAT_EINVAL, and its device stays open to every writer.
 *
 * BLOCK_RELEASE: the owner gives the claim up before it ends (the
 * installer, once the disk is laid out, to fill a partition through
 * diskpart). From anyone else: RAT_EPERM; with no claim: nothing to do, 0.
 */

struct block_request {
    uint32_t op;
    uint32_t count;
    uint64_t first;
    /* BLOCK_WRITE: count * BLOCK_SIZE bytes of data follow */
};

struct block_reply {
    int64_t status;         /* 0, or a negative RAT_E* code */
    uint64_t block_count;   /* size of the device, in blocks */
    /* BLOCK_READ: count * BLOCK_SIZE bytes of data follow */
};
