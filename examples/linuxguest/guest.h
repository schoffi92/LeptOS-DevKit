/* linuxguest: what the parts share. */
#ifndef GUEST_H
#define GUEST_H

#include <stddef.h>
#include <stdint.h>

/* boot.c: a Linux kernel into the guest's memory. */
struct kernel {
    uint64_t entry;             /* its 64-bit entry point, guest-physical */
    uint64_t params;            /* struct boot_params, for rsi */
    uint64_t tables;            /* page tables: the first 4 GiB as they are */
};
int load_linux(uint8_t *ram, uint64_t ram_size, const char *kernel, const char *initrd,
               const char *cmdline, struct kernel *out);

/* devices.c: a PC's oldest devices. All are used by the processor's thread
   only, but for serial_type. */
void devices_init(void);
uint32_t port_read(unsigned port, unsigned size);
void port_write(unsigned port, unsigned size, uint32_t value);

uint64_t now_ns(void);
/* a * b / c, while c * b fits in 64 bits. (TinyCC, LeptOS's own compiler, has
   no __int128.) */
static inline uint64_t muldiv(uint64_t a, uint64_t b, uint64_t c)
{
    return a / c * b + a % c * b / c;
}
/* Let time pass: raise the interrupts that are due. When the next is, in
   ns of now_ns (UINT64_MAX: none). idle: the guest waits. */
uint64_t devices_tick(int idle);

int pic_pending(void);          /* the vector to interrupt with, or -1 */
void pic_taken(void);           /* the processor took it */

int serial_type(uint8_t c);     /* a key for the guest: 0 no room, try later */

extern int guest_over;          /* the guest asked for a reset */

#endif
