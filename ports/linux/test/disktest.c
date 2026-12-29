/*
 * disktest.c - the disk file (../disk.c) against a plain copy in memory:
 * random writes, reads, discards and flushes; and "power cuts": the file as
 * it was at some moment after a flush, opened again, must have at least all
 * that was flushed. disktest DIR SEED
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../disk.h"
#include "../virtio.h"

int queue_take(struct device *d, int q, struct request *r) { (void)d; (void)q; (void)r; return 0; }
void queue_done(struct device *d, int q, const struct request *r, uint32_t w) { (void)d; (void)q; (void)r; (void)w; }
void device_interrupt(struct device *d) { (void)d; }
size_t request_read(const struct request *r, size_t s, void *t, size_t n) { (void)r; (void)s; (void)t; (void)n; return 0; }
size_t request_write(const struct request *r, size_t s, const void *f, size_t n) { (void)r; (void)s; (void)f; (void)n; return 0; }
size_t request_in_size(const struct request *r) { (void)r; return 0; }

#define SIZE (64u * DISK_BLOCK)
static unsigned char now[SIZE], flushed[SIZE], b[SIZE], maybe[SIZE];     /* maybe: changed since the flush */
static int bad;
static void check(int ok, const char *what) { if (!ok) { printf("FAIL: %s\n", what); bad = 1; exit(1); } }

static void copy_file(const char *from, const char *to)
{
    static char t[65536];
    int a = open(from, O_RDONLY), c = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    ssize_t n;
    while ((n = read(a, t, sizeof t)) > 0) check(write(c, t, (size_t)n) == n, "copy");
    close(a);
    close(c);
}

int main(int argc, char **argv)
{
    char path[300], cut[300];
    if (argc != 3) return 2;
    srand((unsigned)atoi(argv[2]));
    snprintf(path, sizeof path, "%s/d%s", argv[1], argv[2]);
    snprintf(cut, sizeof cut, "%s/c%s", argv[1], argv[2]);
    struct disk_header h = { DISK_MAGIC, 1, DISK_BLOCK, SIZE };
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
    check(write(fd, &h, sizeof h) == sizeof h && ftruncate(fd, DISK_BLOCK) == 0, "make");
    close(fd);
    struct disk *d = disk_open(path);
    check(d && disk_size(d) == SIZE, "open");
    int cuts = 0;
    for (int i = 0; i < 20000; i++) {
        size_t n = 512u * (size_t)(1 + rand() % (rand() % 8 ? 16 : 400)), at = 512u * (size_t)(rand() % (int)(SIZE / 512));
        if (at + n > SIZE) n = SIZE - at;
        int what = rand() % 100;
        if (what < 50) {
            int v = rand() % 4 ? rand() : 0;
            for (size_t j = 0; j < n; j++) b[j] = v ? (unsigned char)(v + (int)(j / 512)) : 0;
            check(disk_write(d, at, b, n) == 0, "write");
            memcpy(now + at, b, n);
            memset(maybe + at, 1, n);
        } else if (what < 85) {
            check(disk_read(d, at, b, n) == 0 && !memcmp(b, now + at, n), "read");
        } else if (what < 92) {
            check(disk_discard(d, at, n) == 0, "discard");
            /* What a discard leaves: whole blocks are zeros, the rest is as it was. */
            for (size_t p = (at + DISK_BLOCK - 1) / DISK_BLOCK * DISK_BLOCK; p + DISK_BLOCK <= at + n; p += DISK_BLOCK) {
                memset(now + p, 0, DISK_BLOCK);
                memset(maybe + p, 1, DISK_BLOCK);
            }
        } else if (what < 98) {
            check(disk_flush(d) == 0, "flush");
            memcpy(flushed, now, SIZE);
            memset(maybe, 0, SIZE);
        } else if (cuts < 150) {                /* the power goes */
            cuts++;
            copy_file(path, cut);
            struct disk *e = disk_open(cut);
            check(e != NULL, "open after a power cut");
            check(disk_read(e, 0, b, SIZE) == 0, "read after a power cut");
            for (size_t j = 0; j < SIZE; j++) if (!maybe[j] && b[j] != flushed[j]) check(0, "flushed data after a power cut");
            disk_close(e);
        }
        if (i % 5000 == 4999) {                 /* closed in good order */
            disk_flush(d);
            disk_close(d);
            d = disk_open(path);
            check(d && disk_read(d, 0, b, SIZE) == 0 && !memcmp(b, now, SIZE), "opened again");
            memcpy(flushed, now, SIZE);
            memset(maybe, 0, SIZE);
        }
    }
    check(lseek(open(path, O_RDONLY), 0, SEEK_END) <= (off_t)(1 + 64 + 64) * DISK_BLOCK, "the file grows without end");
    check(disk_write(d, SIZE - 512, b, 1024) != 0 && disk_read(d, ~0ull, b, 512) != 0, "outside the disk");
    disk_close(d);
    h.magic++;
    fd = open(path, O_WRONLY);
    check(write(fd, &h, 8) == 8, "spoil");
    check(disk_open(path) == NULL && errno == EINVAL, "a damaged file");
    printf("PASS: disk, seed %s, %d power cuts\n", argv[2], cuts);
    return bad;
}
