/* disk.c: see disk.h. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "disk.h"
#include "virtio.h"

#define PER_PAGE 1024u          /* numbers in 4096 bytes of the table */

struct disk {
    int fd;
    uint64_t size;
    uint32_t parts;             /* numbers in the table */
    uint32_t *table;
    uint8_t *dirty;             /* one a page of the table */
    int any_dirty;
    uint32_t end;               /* blocks 1..end-1 have been used */
    uint32_t *spare, *going;    /* free blocks; ... that the written table may still name */
    uint32_t spares, spare_room, goings, going_room;
};

static int all(int fd, uint64_t at, void *p, size_t n, int out)
{
    while (n) {
        ssize_t k = out ? pwrite(fd, p, n, (off_t)at) : pread(fd, p, n, (off_t)at);
        if (k < 0 && errno == EINTR) continue;
        if (k == 0 && !out) { memset(p, 0, n); return 0; }      /* past the end: never written */
        if (k <= 0) return -1;
        p = (uint8_t *)p + k;
        at += (uint64_t)k;
        n -= (size_t)k;
    }
    return 0;
}

static uint64_t where(const struct disk *d, uint32_t block)
{
    uint64_t table = (DISK_HEADER + (uint64_t)d->parts * 4 + DISK_BLOCK - 1) / DISK_BLOCK * DISK_BLOCK;
    return table + (uint64_t)(block - 1) * DISK_BLOCK;
}

struct disk *disk_open(const char *path)
{
    struct disk_header h;
    struct disk *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->fd = open(path, O_RDWR);
    if (d->fd < 0) goto no;
    struct flock whole = { .l_type = F_WRLCK, .l_whence = SEEK_SET };
    if (fcntl(d->fd, F_SETLK, &whole) != 0) {
        errno = EBUSY;
        goto no;
    }
    errno = EINVAL;
    if (all(d->fd, 0, &h, sizeof h, 0) != 0 || h.magic != DISK_MAGIC || h.version != 1 || h.block != DISK_BLOCK ||
        !h.size || h.size % DISK_BLOCK || h.size > (uint64_t)DISK_BLOCK << 26) goto no;
    d->size = h.size;
    d->parts = (uint32_t)(h.size / DISK_BLOCK);
    uint32_t pages = (d->parts + PER_PAGE - 1) / PER_PAGE;
    d->table = calloc(pages, 4096);
    d->dirty = calloc(pages, 1);
    if (!d->table || !d->dirty) { errno = ENOMEM; goto no; }
    if (all(d->fd, DISK_HEADER, d->table, (size_t)d->parts * 4, 0) != 0) goto no;
    /* Which blocks are in use: each once, and all below the file's end. */
    off_t length = lseek(d->fd, 0, SEEK_END);
    uint64_t begin = where(d, 1);
    uint32_t most = (uint64_t)length > begin ? (uint32_t)(((uint64_t)length - begin + DISK_BLOCK - 1) / DISK_BLOCK) : 0;
    uint8_t *used = calloc((size_t)most / 8 + 1, 1);
    if (!used) goto no;
    d->end = most + 1;
    for (uint32_t i = 0; i < d->parts; i++) {
        uint32_t b = d->table[i];
        if (!b) continue;
        if (b > most || used[b / 8] >> (b % 8) & 1) { free(used); errno = EINVAL; goto no; }
        used[b / 8] |= (uint8_t)(1 << b % 8);
    }
    uint32_t n = 0;
    for (uint32_t b = 1; b <= most; b++) n += !(used[b / 8] >> (b % 8) & 1);
    if (n && (d->spare = malloc(n * sizeof *d->spare))) {
        d->spare_room = n;
        for (uint32_t b = most; b; b--) if (!(used[b / 8] >> (b % 8) & 1)) d->spare[d->spares++] = b;
    }
    free(used);
    return d;
no:;
    int e = errno;
    disk_close(d);
    errno = e;
    return NULL;
}

void disk_close(struct disk *d)
{
    if (!d) return;
    if (d->fd >= 0) close(d->fd);
    free(d->table);
    free(d->dirty);
    free(d->spare);
    free(d->going);
    free(d);
}

uint64_t disk_size(const struct disk *d) { return d->size; }

static int within(const struct disk *d, uint64_t at, uint64_t n) { return at <= d->size && n <= d->size - at; }

static void name(struct disk *d, uint32_t part, uint32_t block)
{
    d->table[part] = block;
    d->dirty[part / PER_PAGE] = 1;
    d->any_dirty = 1;
}

static int push(uint32_t **list, uint32_t *n, uint32_t *room, uint32_t b)
{
    if (*n == *room) {
        uint32_t more = *room ? *room * 2 : 64;
        uint32_t *p = realloc(*list, more * sizeof *p);
        if (!p) return -1;
        *list = p;
        *room = more;
    }
    (*list)[(*n)++] = b;
    return 0;
}

int disk_read(struct disk *d, uint64_t at, void *to, size_t n)
{
    if (!within(d, at, n)) return -1;
    for (uint8_t *p = to; n;) {
        uint32_t in = (uint32_t)(at % DISK_BLOCK), b = d->table[at / DISK_BLOCK];
        size_t k = DISK_BLOCK - in < n ? DISK_BLOCK - in : n;
        if (!b) memset(p, 0, k);
        else if (all(d->fd, where(d, b) + in, p, k, 0) != 0) return -1;
        p += k;
        at += k;
        n -= k;
    }
    return 0;
}

static int zeros(const uint8_t *p, size_t n)
{
    return n == 0 || (p[0] == 0 && memcmp(p, p + 1, n - 1) == 0);
}

int disk_write(struct disk *d, uint64_t at, const void *from, size_t n)
{
    static uint8_t block[DISK_BLOCK];           /* (one thread writes) */
    if (!within(d, at, n)) return -1;
    for (const uint8_t *p = from; n;) {
        uint32_t part = (uint32_t)(at / DISK_BLOCK), in = (uint32_t)(at % DISK_BLOCK), b = d->table[part];
        size_t k = DISK_BLOCK - in < n ? DISK_BLOCK - in : n;
        if (b) {
            if (all(d->fd, where(d, b) + in, (void *)p, k, 1) != 0) return -1;
        } else if (!zeros(p, k)) {
            /* Whole: a block that was used before has old data in it. */
            int spare = d->spares > 0;
            b = spare ? d->spare[d->spares - 1] : d->end;
            memset(block, 0, sizeof block);
            memcpy(block + in, p, k);
            if (all(d->fd, where(d, b), block, sizeof block, 1) != 0) return -1;
            if (spare) d->spares--; else d->end++;
            name(d, part, b);
        }
        p += k;
        at += k;
        n -= k;
    }
    return 0;
}

int disk_discard(struct disk *d, uint64_t at, uint64_t n)
{
    if (!within(d, at, n)) return -1;
    uint64_t end = (at + n) / DISK_BLOCK;
    for (uint64_t part = (at + DISK_BLOCK - 1) / DISK_BLOCK; part < end; part++) {
        uint32_t b = d->table[part];
        if (b && push(&d->going, &d->goings, &d->going_room, b) == 0) name(d, (uint32_t)part, 0);
    }
    return 0;
}

int disk_flush(struct disk *d)
{
    if (fsync(d->fd) != 0) return -1;
    if (!d->any_dirty) return 0;
    uint32_t pages = (d->parts + PER_PAGE - 1) / PER_PAGE;
    for (uint32_t i = 0; i < pages; i++) {
        if (!d->dirty[i]) continue;
        uint32_t left = d->parts - i * PER_PAGE;
        if (all(d->fd, DISK_HEADER + (uint64_t)i * 4096, d->table + i * PER_PAGE, (left < PER_PAGE ? left : PER_PAGE) * 4, 1) != 0)
            return -1;
    }
    if (fsync(d->fd) != 0) return -1;
    memset(d->dirty, 0, pages);
    d->any_dirty = 0;
    while (d->goings && push(&d->spare, &d->spares, &d->spare_room, d->going[d->goings - 1]) == 0) d->goings--;
    return 0;
}

/* ---- The device ------------------------------------------------------------------ */

#define F_SEG_MAX  (1u << 2)
#define F_BLK_SIZE (1u << 6)
#define F_FLUSH    (1u << 9)
#define F_DISCARD  (1u << 13)
enum { T_READ = 0, T_WRITE = 1, T_FLUSH = 4, T_ID = 8, T_DISCARD = 11 };

static struct __attribute__((packed)) {
    uint64_t sectors;
    uint32_t size_max, seg_max;
    uint8_t geometry[4];
    uint32_t block_size;
    uint8_t topology[8], writeback, unused[3];
    uint32_t discard_sectors, discard_segments, discard_align;
} registers;

static struct disk *the_disk;

static int serve(struct disk *d, const struct request *r, uint32_t *written)
{
    struct { uint32_t type, reserved; uint64_t sector; } h;
    if (request_read(r, 0, &h, sizeof h) != sizeof h) return 1;
    uint64_t at = h.sector * 512;
    size_t skip = sizeof h;
    switch (h.type) {
    case T_READ:
        if (h.sector > d->size / 512) return 1;
        for (int i = r->out_count; i < r->out_count + r->in_count; i++) {
            /* The last byte of all is the status. */
            uint32_t n = r->segs[i].size - (i == r->out_count + r->in_count - 1);
            if (disk_read(d, at, r->segs[i].at, n) != 0) return 1;
            at += n;
            *written += n;
        }
        return 0;
    case T_WRITE:
        if (h.sector > d->size / 512) return 1;
        for (int i = 0; i < r->out_count; i++) {
            if (skip >= r->segs[i].size) { skip -= r->segs[i].size; continue; }
            uint32_t n = r->segs[i].size - (uint32_t)skip;
            if (disk_write(d, at, r->segs[i].at + skip, n) != 0) return 1;
            at += n;
            skip = 0;
        }
        return 0;
    case T_FLUSH: return disk_flush(d) != 0;
    case T_DISCARD: {
        struct { uint64_t sector; uint32_t count, flags; } part;
        for (; request_read(r, skip, &part, sizeof part) == sizeof part; skip += sizeof part)
            if (part.sector > d->size / 512 || disk_discard(d, part.sector * 512, (uint64_t)part.count * 512) != 0) return 1;
        return 0;
    }
    case T_ID: {
        char id[20] = "leptos-disk";
        *written += (uint32_t)request_write(r, 0, id, sizeof id);
        return 0;
    }
    }
    return 2;                                   /* not known */
}

static void work(struct device *v)
{
    static struct request r;
    int any = 0;
    while (queue_take(v, 0, &r)) {
        size_t room = request_in_size(&r);
        uint32_t written = 0;
        if (!room) continue;
        uint8_t status = (uint8_t)serve(the_disk, &r, &written);
        request_write(&r, room - 1, &status, 1);
        queue_done(v, 0, &r, written + 1);
        any = 1;
    }
    if (any) device_interrupt(v);
}

struct device *disk_device(struct disk *d)
{
    static struct device v = {
        .name = "disk", .virtio_id = 2, .class_code = 0x010000, .queues = 1, .work = work,
        .features = F_SEG_MAX | F_BLK_SIZE | F_FLUSH | F_DISCARD, .config = &registers, .config_size = sizeof registers,
    };
    the_disk = d;
    registers.sectors = d->size / 512;
    registers.seg_max = 126;
    registers.block_size = 512;
    registers.discard_sectors = 1u << 22;       /* 2 GiB at a time */
    registers.discard_segments = 1;
    registers.discard_align = DISK_BLOCK / 512;
    return &v;
}
