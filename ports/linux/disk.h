/*
 * disk.h: the guest's disk, in one file that grows as it is used.
 *
 * The file: a header of 4096 bytes, a table with one 32-bit number for each
 * 64 KiB of the disk, then blocks of 64 KiB. A number says which block has
 * that part; 0: none yet, it reads as zeros. All numbers are little-endian.
 *
 * What the guest has flushed is safe: blocks are written out before the
 * table that names them, and a block that was given up is used again only
 * after a table without it has been written.
 */
#ifndef DISK_H
#define DISK_H

#include <stddef.h>
#include <stdint.h>

#define DISK_MAGIC   0x314B5349444B5842ull      /* "BXKDISK1" */
#define DISK_BLOCK   65536u
#define DISK_HEADER  4096u

struct disk_header {
    uint64_t magic;
    uint32_t version;           /* 1 */
    uint32_t block;             /* DISK_BLOCK */
    uint64_t size;              /* of the disk, bytes */
};

struct disk;
struct disk *disk_open(const char *path);       /* NULL: errno, or EINVAL: not one of these */
void disk_close(struct disk *d);
uint64_t disk_size(const struct disk *d);
/* 0, or -1. Within the disk only. */
int disk_read(struct disk *d, uint64_t at, void *to, size_t n);
int disk_write(struct disk *d, uint64_t at, const void *from, size_t n);
int disk_discard(struct disk *d, uint64_t at, uint64_t n);      /* it may read as zeros now */
int disk_flush(struct disk *d);

/* The virtio device for it. */
struct device *disk_device(struct disk *d);

#endif
