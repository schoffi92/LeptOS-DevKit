/* guest.h: what the parts of the machine share. */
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

/* pc.c: used by the processor's thread only. */
void devices_init(void);
uint32_t port_read(unsigned port, unsigned size);
void port_write(unsigned port, unsigned size, uint32_t value);

uint64_t now_ns(void);
/* Let time pass: raise the interrupts that are due. When the next is, in
   ns of now_ns (UINT64_MAX: none). idle: the guest waits. */
uint64_t devices_tick(int idle);

int pic_pending(void);          /* the vector to interrupt with, or -1 */
void pic_taken(void);           /* the processor took it */

extern int guest_over;          /* the guest asked for a reset */
extern int show_messages;       /* the kernel's messages: to stderr as they come */
void serial_last(void);         /* the last of them, if they were not shown */

/* machine.c: the guest itself. */
struct machine {
    const char *kernel, *initrd;
    unsigned mib;               /* memory; 0: as much as is sensible */
};
/* Makes it: 0, or -1 with the reason said on stderr. */
int machine_make(struct machine *m);
/* The guest until it is over: 0, or -1 when it broke. */
int machine_run(void);
/* From any thread: a device has news, look at once. */
void machine_wake(void);
/* From any thread: end it now, whatever it does. */
void machine_kill(void);

#endif
