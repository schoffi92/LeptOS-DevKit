#pragma once

/*
 * RatFS on-disk format, version 11. Shared by the filesystem driver (fs)
 * and the image builder (tools/mkratfs).
 *
 *   block 0                       superblock (in its first 512 bytes)
 *   blocks bitmap_start ...       block bitmap: 1 bit per block, 1 = used
 *   blocks inode_start ...        inode table: 64-byte inodes
 *   blocks data_start ...         file data and pointer blocks
 *
 * Directories (version 4): inode RATFS_ROOT is the root directory. A
 * directory's data is a list of 32-byte entries (inode number + name);
 * entry inode 0 means "free slot". Every directory starts with "." (itself)
 * and ".." (its parent; the root's parent is the root). Inode 0 is never
 * used, so that 0 can mean "none" in an entry.
 *
 * All numbers are little endian. Block number 0 means "no block": block 0
 * is the superblock and can never belong to a file.
 *
 * History, each version readable by the next:
 *   1  512-byte blocks; direct + indirect blocks (files up to 67 KiB)
 *   2  adds the double-indirect block, in the inode field version 1 left
 *      zero (files up to 8 MiB)
 *   3  the block size may be 512, 2048 or 4096 bytes (superblock field
 *      block_size; it was always 512 before)
 *   4  directories: names move from the inodes into directory entries,
 *      inodes get a type. Not readable from older images: converting would
 *      rewrite the whole inode table in place, and a crash in the middle
 *      would leave neither format. (Drive images are built fresh.)
 *   5  permissions: every inode gets an owner (uid), a group (gid) and a
 *      mode (rwx bits for owner, group, others, plus the sticky bit), in
 *      fields version 4 left zero. A version 4 image is converted when
 *      mounted: everything becomes root's, mode 0755; the inodes are
 *      written first and the version last, and a version 4 server ignores
 *      the new fields, so a crash in between leaves a good v4 image.
 *   6  symbolic links: a new inode type (RATFS_SYMLINK) whose data is the
 *      target path. On-disk layout is unchanged from v5 (only a new type
 *      value), so v5 images without links read fine either way.
 *   7  the inode bitmap and the free counts in the superblock.
 *   8  128-byte directory entries: names of up to 123 characters. Not
 *      readable from older images (reformat).
 *   9  big files and volumes: the inode's size gets 32 more bits (size_hi)
 *      and a triple-indirect block, in words version 8 left zero; the
 *      superblock gets a state (clean, in use, errors), a mount count and
 *      the time of the last check, also where version 8 had zeros. So a
 *      version 8 image reads as version 9 unchanged (a clean volume with
 *      small files); the server writes 9 into it when it mounts it to
 *      write.
 *  10  named pipes: a new inode type (RATFS_FIFO) with no data -- its bytes
 *      go through the pty service. Nothing else changes: a version 9 image
 *      reads as version 10, and the server writes 10 into it when it
 *      mounts it to write (an older server then refuses it, rather than
 *      mistake a FIFO for something else).
 *  11  modification times: the inode's mtime, in a word every older version
 *      left zero, which reads as "not known". A version 10 image reads as
 *      version 11; the server writes 11 when it mounts it to write.
 *
 * Optional metadata journal (version-neutral): a filesystem may reserve a
 * journal region between the inode table and the data area, named by the
 * superblock fields journal_start/journal_blocks. journal_blocks == 0 means
 * "no journal", which is every image built without one -- including every
 * image from before this field existed, since block 0 is zero-padded. So the
 * journal needs no version bump: its presence is read from the field, not the
 * version. See docs/ratfs_journal.md.
 */

#include <stdint.h>

#define RATFS_MAGIC          "RATFS01"     /* 8 bytes with the 0 */
#define RATFS_VERSION        11
#define RATFS_OLDEST_VERSION 8             /* v8 widened directory entries: reformat */
#define RATFS_SECTOR_SIZE    512           /* the superblock fits in one sector */
#define RATFS_MAX_BLOCK_SIZE 4096
#define RATFS_NAME_MAX       124           /* including the 0: 123 characters (v8; was 27) */
#define RATFS_DIRECT         6
#define RATFS_ROOT           1             /* the root directory's inode */
#define RATFS_PATH_MAX       256           /* including the 0 */

struct ratfs_super {
    char magic[8];
    uint32_t version;
    uint32_t block_size;        /* 512, 2048 or 4096 (always 512 before v3) */
    uint32_t block_count;       /* blocks in the whole filesystem */
    uint32_t bitmap_start;
    uint32_t bitmap_blocks;
    uint32_t inode_start;
    uint32_t inode_blocks;
    uint32_t inode_count;
    uint32_t data_start;        /* first block files may use */
    uint32_t journal_start;     /* first journal block, 0 if no journal */
    uint32_t journal_blocks;    /* journal size in blocks, 0 = no journal */
    /* v7: the inode bitmap (one bit per inode, between the block bitmap and
       the inode table) and the free counts it lets us keep without scanning. */
    uint32_t ibitmap_start;     /* first inode-bitmap block */
    uint32_t ibitmap_blocks;    /* inode-bitmap size in blocks */
    uint32_t free_inodes;       /* free inodes (a hint; fsck/repair rebuilds) */
    uint32_t free_blocks;       /* free data blocks (a hint) */
    /* v9 (all 0 in a version 8 superblock, which reads as "clean"). */
    uint32_t state;             /* RATFS_STATE_*: how the volume was left */
    uint32_t mount_count;       /* mounts to write since the format */
    uint64_t last_check;        /* when a checker last found it clean (s since 1970) */
    uint32_t features;          /* RATFS_FEATURE_* bits; none are defined yet */
};

/* superblock state: the server sets IN_USE before its first change and CLEAN
   again when it has been idle (everything written); a checker sets ERRORS
   when it leaves something unfixed, and CLEAN when the volume is whole. A
   volume that is not CLEAN at boot is checked before it is mounted. */
#define RATFS_STATE_CLEAN  0
#define RATFS_STATE_IN_USE 1
#define RATFS_STATE_ERRORS 2

#define RATFS_JOURNAL_BLOCKS 16     /* region mkratfs -j reserves (one slot) */

/*
 * Journal transaction (one slot). The region's first block holds this header;
 * the `count` block images follow in the next blocks. The header fits one
 * sector, so writing it is the atomic commit point: a header whose magic and
 * csum both validate means "complete, replay me"; anything else is ignored.
 * csum is an FNV-1a over seq, count, target[0..count) and the image blocks, so
 * a torn image write is caught too (the sum will not match).
 */
#define RATFS_JRN_MAGIC "RATJRN1"           /* 8 bytes with the 0 */
#define RATFS_JRN_MAX   15                  /* block images per transaction */

struct ratfs_jhdr {
    char magic[8];                          /* RATFS_JRN_MAGIC when committed */
    uint64_t seq;                           /* increments each commit; 0 = empty */
    uint32_t count;                         /* block images that follow */
    uint32_t target[RATFS_JRN_MAX];         /* fs block each image belongs to */
    uint32_t csum;                          /* FNV-1a over the fields below+images */
};
_Static_assert(sizeof(struct ratfs_jhdr) <= RATFS_SECTOR_SIZE, "journal header must fit a sector");

static inline uint32_t ratfs_fnv1a(uint32_t h, const void *data, uint64_t n)
{
    const uint8_t *p = (const uint8_t *)data;
    for (uint64_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

/* The checksum over a header's seq/count/target[], not counting the images;
   the caller folds each image block in afterwards with ratfs_fnv1a. */
static inline uint32_t ratfs_jcsum_fields(const struct ratfs_jhdr *h)
{
    uint32_t c = ratfs_fnv1a(2166136261u, &h->seq, sizeof h->seq);
    c = ratfs_fnv1a(c, &h->count, sizeof h->count);
    return ratfs_fnv1a(c, h->target, (uint64_t)h->count * sizeof h->target[0]);
}

enum ratfs_type {
    RATFS_FREE    = 0,
    RATFS_FILE    = 1,
    RATFS_DIR     = 2,
    RATFS_SYMLINK = 3,          /* data is the target path (v6) */
    RATFS_FIFO    = 4,          /* a named pipe: no data (v10) */
};

/* Mode bits (the same values as POSIX). Each class has r (4), w (2) and
   x (1): owner << 6, group << 3, others << 0. */
#define RATFS_MODE_PERMS   0777
#define RATFS_MODE_STICKY  01000           /* directory: only an entry's owner
                                              (or the directory's, or root)
                                              may delete it, as in /tmp */
#define RATFS_MODE_SETUID  04000           /* file: runs as its owner (exec,
                                              root volume only) */
#define RATFS_MODE_SETGID  02000           /* file: runs with its group */
#define RATFS_MODE_DEFAULT 0755            /* what a v4 inode becomes */

/* One file or directory. Its name is in the directory that holds it. */
struct ratfs_inode {
    uint16_t type;                      /* enum ratfs_type */
    uint16_t mode;                      /* v5: RATFS_MODE_* bits */
    uint32_t size_lo;                   /* bytes, the low 32 bits (ratfs_size) */
    uint32_t direct[RATFS_DIRECT];      /* the first 6 blocks */
    uint32_t indirect;                  /* block holding the next block numbers */
    uint32_t double_indirect;           /* block holding numbers of indirect blocks */
    uint32_t uid;                       /* v5: the owner */
    uint32_t gid;                       /* v5: the group */
    uint32_t size_hi;                   /* v9: the size's high 32 bits */
    uint32_t triple_indirect;           /* v9: block holding numbers of
                                           double-indirect blocks */
    uint32_t mtime;                     /* v11: when the contents last changed,
                                           seconds since 1970, UTC (to 2106);
                                           0: not known */
    uint32_t reserved;                  /* 0 */
};

static inline uint64_t ratfs_size(const struct ratfs_inode *ino)
{
    return (uint64_t)ino->size_hi << 32 | ino->size_lo;
}

static inline void ratfs_set_size(struct ratfs_inode *ino, uint64_t size)
{
    ino->size_lo = (uint32_t)size;
    ino->size_hi = (uint32_t)(size >> 32);
}

/* One entry of a directory. */
struct ratfs_dirent {
    uint32_t inode;                     /* 0: a free slot */
    char name[RATFS_NAME_MAX];          /* 0-terminated */
};

_Static_assert(sizeof(struct ratfs_inode) == 64, "inode must be 64 bytes");
_Static_assert(sizeof(struct ratfs_dirent) == 128, "directory entry must be 128 bytes");
_Static_assert(sizeof(struct ratfs_super) <= RATFS_SECTOR_SIZE, "superblock must fit a sector");

/* Everything that depends on the block size. */

static inline int ratfs_block_size_ok(uint32_t bs)
{
    return bs == 512 || bs == 2048 || bs == 4096;
}

static inline uint32_t ratfs_ptrs_per_block(uint32_t bs)     /* 128, 512, 1024 */
{
    return bs / 4;
}

static inline uint32_t ratfs_inodes_per_block(uint32_t bs)   /* 8, 32, 64 */
{
    return bs / (uint32_t)sizeof(struct ratfs_inode);
}

/* Which blocks of a file each level holds: RATFS_DIRECT direct blocks,
   then ppb through the indirect block, ppb^2 through the double-indirect
   one and ppb^3 through the triple-indirect one (v9). */
static inline uint64_t ratfs_max_file_blocks(uint32_t bs)
{
    uint64_t p = ratfs_ptrs_per_block(bs);
    return RATFS_DIRECT + p + p * p + p * p * p;
}

/* Largest file: 1 GiB at 512-byte blocks, 256 GiB at 2048, 4 TiB at 4096. */
static inline uint64_t ratfs_max_file_size(uint32_t bs)
{
    return ratfs_max_file_blocks(bs) * bs;
}

/* Where block `index` of a file is. Returns the level: 0 for direct[idx[0]];
   1, 2 or 3 for the indirect, double- or triple-indirect tree, with idx[0]
   the entry in the top pointer block, idx[1] in the next one down, and so
   on (level entries in all). -1: past the largest file. */
static inline int ratfs_block_path(uint32_t bs, uint64_t index, uint32_t idx[3])
{
    uint64_t p = ratfs_ptrs_per_block(bs);
    if (index < RATFS_DIRECT) {
        idx[0] = (uint32_t)index;
        return 0;
    }
    index -= RATFS_DIRECT;
    uint64_t span = p;
    for (int level = 1; level <= 3; level++) {
        if (index < span) {
            for (int k = level - 1; k >= 0; k--) {
                idx[k] = (uint32_t)(index % p);
                index /= p;
            }
            return level;
        }
        index -= span;
        span *= p;
    }
    return -1;
}

/* The inode's pointer to the top block of the tree at `level` (1 to 3). */
static inline uint32_t *ratfs_tree_root(struct ratfs_inode *ino, int level)
{
    return level == 1 ? &ino->indirect : level == 2 ? &ino->double_indirect
                                                    : &ino->triple_indirect;
}

/* Is the superblock's geometry self-consistent, for a device of
   `device_blocks` filesystem blocks? (Magic, version and block size are
   checked first, by the caller; this is the layout.) */
static inline int ratfs_geometry_ok(const struct ratfs_super *sb, uint64_t device_blocks)
{
    uint64_t bits = (uint64_t)sb->block_size * 8;
    uint32_t ipb = ratfs_inodes_per_block(sb->block_size);
    return sb->block_count <= device_blocks &&
        sb->bitmap_start == 1 && sb->bitmap_blocks != 0 &&
        (uint64_t)sb->bitmap_blocks * bits >= sb->block_count &&
        (uint64_t)sb->bitmap_blocks <= sb->block_count &&
        sb->ibitmap_start == sb->bitmap_start + sb->bitmap_blocks &&
        sb->ibitmap_blocks != 0 && (uint64_t)sb->ibitmap_blocks * bits >= sb->inode_count &&
        (uint64_t)sb->ibitmap_blocks <= sb->block_count &&
        sb->inode_start == sb->ibitmap_start + sb->ibitmap_blocks &&
        sb->inode_blocks != 0 && sb->inode_count > RATFS_ROOT &&
        (uint64_t)sb->inode_count <= (uint64_t)sb->inode_blocks * ipb &&
        sb->journal_start == (sb->journal_blocks ? sb->inode_start + sb->inode_blocks : 0) &&
        (uint64_t)sb->data_start == (uint64_t)sb->inode_start + sb->inode_blocks + sb->journal_blocks &&
        sb->data_start < sb->block_count &&
        sb->free_inodes < sb->inode_count && sb->free_blocks <= sb->block_count;
}
