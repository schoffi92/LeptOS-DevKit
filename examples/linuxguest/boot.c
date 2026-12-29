/*
 * boot.c: puts a Linux kernel, its initrd and its command line into the
 * guest's memory, as Linux's "64-bit boot protocol" wants them
 * (Documentation/x86/boot.rst). A bzImage or an uncompressed ELF vmlinux.
 */

#include <elf.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "guest.h"

#define TABLES   0x9000         /* 6 pages */
#define PARAMS   0x10000
#define CMDLINE  0x20000
#define HIGH     0x100000

/* Offsets in struct boot_params (the "zero page"). */
#define E820_COUNT  0x1E8
#define HDR         0x1F1
#define HDR_END     0x290
#define E820_TABLE  0x2D0

static void put16(uint8_t *p, uint16_t v) { memcpy(p, &v, sizeof v); }
static void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, sizeof v); }
static void put64(uint8_t *p, uint64_t v) { memcpy(p, &v, sizeof v); }
static uint16_t get16(const uint8_t *p) { uint16_t v; memcpy(&v, p, sizeof v); return v; }
static uint32_t get32(const uint8_t *p) { uint32_t v; memcpy(&v, p, sizeof v); return v; }
static uint64_t get64(const uint8_t *p) { uint64_t v; memcpy(&v, p, sizeof v); return v; }

/* size bytes of the file from offset, all of them. */
static int read_at(int fd, uint64_t offset, void *to, uint64_t size)
{
    if (lseek(fd, (off_t)offset, SEEK_SET) < 0)
        return -1;
    for (uint8_t *p = to; size;) {
        ssize_t n = read(fd, p, size > 1 << 20 ? 1 << 20 : size);
        if (n <= 0)
            return -1;
        p += n;
        size -= (uint64_t)n;
    }
    return 0;
}

static int fits(uint64_t start, uint64_t size, uint64_t ram_size)
{
    return start >= HIGH && start <= ram_size && size <= ram_size - start;
}

/* An ELF file's segments to their physical addresses. */
static int load_elf(int fd, uint8_t *ram, uint64_t ram_size, uint64_t *entry, uint64_t *end)
{
    Elf64_Ehdr e;
    if (read_at(fd, 0, &e, sizeof e) != 0 || e.e_ident[EI_CLASS] != ELFCLASS64 ||
        e.e_machine != EM_X86_64 || e.e_phentsize != sizeof(Elf64_Phdr))
        return -1;
    *entry = e.e_entry;
    *end = 0;
    for (unsigned i = 0; i < e.e_phnum; i++) {
        Elf64_Phdr p;
        if (read_at(fd, e.e_phoff + i * sizeof p, &p, sizeof p) != 0)
            return -1;
        if (p.p_type != PT_LOAD)
            continue;
        if (p.p_filesz > p.p_memsz || !fits(p.p_paddr, p.p_memsz, ram_size) ||
            read_at(fd, p.p_offset, ram + p.p_paddr, p.p_filesz) != 0)
            return -1;
        if (p.p_paddr + p.p_memsz > *end)
            *end = p.p_paddr + p.p_memsz;
    }
    return *end ? 0 : -1;
}

/* A bzImage: its header goes into boot_params, the rest unpacks itself. */
static int load_bzimage(int fd, uint8_t *ram, uint64_t ram_size, const uint8_t *head, uint64_t file_size,
                        uint64_t *entry, uint64_t *end)
{
    unsigned sectors = head[HDR] ? head[HDR] : 4;
    uint64_t skip = (sectors + 1) * 512;
    if (get16(head + 0x206) < 0x20C || !(get16(head + 0x236) & 1)) {
        fprintf(stderr, "linuxguest: this kernel has no 64-bit entry point\n");
        return -1;
    }
    uint64_t at = get64(head + 0x258);              /* where it likes to be */
    uint64_t room = get32(head + 0x260);            /* ... and needs, to unpack */
    if (skip >= file_size || !fits(at, room, ram_size) || !fits(at, file_size - skip, ram_size) ||
        read_at(fd, skip, ram + at, file_size - skip) != 0)
        return -1;
    unsigned header_end = 0x202 + head[0x201];
    if (header_end > HDR_END)
        header_end = HDR_END;
    memcpy(ram + PARAMS + HDR, head + HDR, header_end - HDR);
    *entry = at + 0x200;
    *end = at + (room > file_size ? room : file_size);
    return 0;
}

int load_linux(uint8_t *ram, uint64_t ram_size, const char *kernel, const char *initrd,
               const char *cmdline, struct kernel *out)
{
    static uint8_t head[4096];
    struct stat st;
    uint64_t end = 0;
    int fd = open(kernel, O_RDONLY);
    if (fd < 0 || fstat(fd, &st) != 0 || read_at(fd, 0, head, sizeof head) != 0) {
        perror(kernel);
        return -1;
    }
    int r = memcmp(head, ELFMAG, SELFMAG) == 0
                ? load_elf(fd, ram, ram_size, &out->entry, &end)
            : memcmp(head + 0x202, "HdrS", 4) == 0
                ? load_bzimage(fd, ram, ram_size, head, (uint64_t)st.st_size, &out->entry, &end)
                : -1;
    close(fd);
    if (r != 0) {
        fprintf(stderr, "linuxguest: %s: not a 64-bit Linux kernel, damaged, or too large for the guest\n",
                kernel);
        return -1;
    }

    uint8_t *p = ram + PARAMS;
    put16(p + 0x1FE, 0xAA55);
    memcpy(p + 0x202, "HdrS", 4);
    p[0x210] = 0xFF;                                /* a loader without a number */
    p[0x211] |= 1;                                  /* the kernel is loaded high */
    put32(p + 0x228, CMDLINE);
    snprintf((char *)ram + CMDLINE, 2048, "%s", cmdline);

    if (initrd) {
        fd = open(initrd, O_RDONLY);
        if (fd < 0 || fstat(fd, &st) != 0) {
            perror(initrd);
            return -1;
        }
        uint64_t size = (uint64_t)st.st_size, top = ram_size < 0x37FFF000 ? ram_size : 0x37FFF000;
        uint64_t at = size < top ? (top - size) & ~4095ull : 0;
        if (at < end || read_at(fd, 0, ram + at, size) != 0) {
            fprintf(stderr, "linuxguest: %s does not fit beside the kernel\n", initrd);
            return -1;
        }
        close(fd);
        put32(p + 0x218, (uint32_t)at);
        put32(p + 0x21C, (uint32_t)size);
    }

    /* The memory map: what a PC has below 640 KiB and from 1 MiB on. */
    static const uint64_t start[2] = { 0, HIGH };
    uint64_t size[2] = { 0x9FC00, ram_size - HIGH };
    for (int i = 0; i < 2; i++) {
        put64(p + E820_TABLE + i * 20, start[i]);
        put64(p + E820_TABLE + i * 20 + 8, size[i]);
        put32(p + E820_TABLE + i * 20 + 16, 1);
    }
    p[E820_COUNT] = 2;

    put64(ram + TABLES, (TABLES + 0x1000) | 3);
    for (uint64_t i = 0; i < 4; i++)
        put64(ram + TABLES + 0x1000 + i * 8, (TABLES + 0x2000 + i * 0x1000) | 3);
    for (uint64_t i = 0; i < 4 * 512; i++)
        put64(ram + TABLES + 0x2000 + i * 8, i << 21 | 0x83);

    out->params = PARAMS;
    out->tables = TABLES;
    return 0;
}
