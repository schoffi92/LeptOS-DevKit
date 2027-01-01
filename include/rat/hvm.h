#pragma once

#include <stdint.h>

/*
 * SYS_HVM: virtual machines run by the processor itself
 * (docs/virtual-machines.md). hvm(op, ...):
 *   INFO  hvm(RAT_HVM_INFO, &rat_hvm_info, size): what this computer can
 *         do -> 0. At most `size` bytes are written, so the record may
 *         grow; anyone may ask.
 *   CREATE   hvm(RAT_HVM_CREATE): a guest, empty. A process has one at most
 *         (RAT_EEXIST) -> 0; RAT_ENXIO where guests cannot run; RAT_EPERM
 *         without a grant (ask virtd first: rat/virt.h). It ends with the
 *         process, or its exec; a forked child has none.
 *   DESTROY  hvm(RAT_HVM_DESTROY): it goes, and its memory -> 0
 *   MEMORY   hvm(RAT_HVM_MEMORY, &rat_hvm_memory): give it memory -> 0;
 *         RAT_ENOSPC past a limit of its grant
 *   GRANT    hvm(RAT_HVM_GRANT, &rat_hvm_grant): root only. Process pid may
 *         make one guest -> 0
 * Without a guest DESTROY and MEMORY are RAT_ENOENT.
 */
#define RAT_HVM_INFO    0
#define RAT_HVM_CREATE  1
#define RAT_HVM_DESTROY 2
#define RAT_HVM_MEMORY  3
#define RAT_HVM_GRANT   4

/* virtd's answer to a program that may have a guest. CREATE uses it up. */
struct rat_hvm_grant {
    uint64_t pid;
    uint64_t guest_max;         /* the most memory this guest may have, bytes */
    uint64_t all_max;           /* ... and with it all guests together */
};
/* (Whatever it says, a tenth of the RAM is never given to guests.) */

/* Zeroed memory at guest-physical address `guest`. The program finds the
   same memory at `address`: what one writes, the other sees. Pages cost
   memory from their first use. munmap, mprotect and mmap over it are
   refused; it goes with the guest. */
struct rat_hvm_memory {
    uint64_t guest, size;       /* in: whole pages, below RAT_HVM_GUEST_END */
    uint64_t flags;             /* in: RAT_HVM_MEM_* */
    uint64_t address;           /* out */
};

#define RAT_HVM_MEM_READONLY 1  /* the guest cannot write to it (the program can) */
#define RAT_HVM_MEMORY_MAX   16 /* pieces */
#define RAT_HVM_GUEST_END    ((uint64_t)1 << 40)

/* rat_hvm_info.state: can guests run, and if not, why. */
#define RAT_HVM_READY       0
#define RAT_HVM_NO_CPU      1   /* the processor has neither AMD SVM nor Intel VT-x */
#define RAT_HVM_INTEL       2   /* (LeptOS before 2026-12-31: Intel VT-x, not usable) */
#define RAT_HVM_FIRMWARE    3   /* the firmware's setup turned it off */
#define RAT_HVM_NO_NESTED   4   /* without nested paging (Intel: EPT and unrestricted guests) */
#define RAT_HVM_TURNED_OFF  5   /* the kernel option nosvm or novmx */
#define RAT_HVM_SOME_CPUS   6   /* not every processor could switch it on */
#define RAT_HVM_NO_MEMORY   7   /* no memory for a processor's save area */

/* rat_hvm_info.features */
#define RAT_HVM_F_NRIP      1   /* gives the address after the instruction a guest stopped at */
#define RAT_HVM_F_FLUSH_ASID 2  /* can flush one guest's translations only */
#define RAT_HVM_F_DECODE    4   /* gives the bytes of an instruction that touched a device */

#define RAT_HVM_VENDOR_AMD   1
#define RAT_HVM_VENDOR_INTEL 2

struct rat_hvm_info {
    uint32_t state;             /* RAT_HVM_READY or the reason */
    uint32_t features;          /* RAT_HVM_F_* */
    uint32_t revision;          /* SVM's; VT-x: of its control block */
    uint32_t asids;             /* address space tags for guests' translations */
    uint32_t cpus;              /* processors with it switched on */
    uint32_t vendor;            /* RAT_HVM_VENDOR_*: guests see a difference (the
                                   hypercall: vmmcall on AMD, vmcall on Intel) */
};

/* ---- A guest's processors --------------------------------------------------
 *
 *   CPU_ADD    hvm(RAT_HVM_CPU_ADD): one more processor, in the state after
 *              a reset -> its number, from 0; RAT_EFULL past RAT_HVM_CPU_MAX
 *   GET_STATE  hvm(RAT_HVM_GET_STATE, cpu, &rat_hvm_state) -> 0
 *   SET_STATE  hvm(RAT_HVM_SET_STATE, cpu, &rat_hvm_state) -> 0
 *   RUN        hvm(RAT_HVM_RUN, cpu, &rat_hvm_run): the calling thread
 *              becomes that processor until the guest does something the
 *              program must see to (run.exit) -> 0
 *   KICK       hvm(RAT_HVM_KICK, cpu): its RUN, now or the next, returns
 *              with RAT_HVM_EXIT_INTERRUPTED -> 0
 * RAT_EBUSY where another thread is running that processor (for DESTROY:
 * any processor); RAT_ENOENT: no such processor.
 */
#define RAT_HVM_CPU_ADD   5
#define RAT_HVM_GET_STATE 6
#define RAT_HVM_SET_STATE 7
#define RAT_HVM_RUN       8
#define RAT_HVM_KICK      9

#define RAT_HVM_CPU_MAX   16

/* attributes: a descriptor's bits 40-47 (type, S, DPL, P) as bits 0-7 and
   52-55 (AVL, L, D/B, G) as bits 8-11. limit is in bytes. */
struct rat_hvm_segment {
    uint16_t selector, attributes;
    uint32_t limit;
    uint64_t base;
};

/* What a program seldom needs: the system registers. */
struct rat_hvm_state {
    struct rat_hvm_segment es, cs, ss, ds, fs, gs, gdtr, ldtr, idtr, tr;
    uint64_t cr0, cr2, cr3, cr4;
    uint64_t dr[4], dr6, dr7;
    uint64_t efer, pat;
    uint64_t star, lstar, cstar, sfmask, kernel_gs_base;
    uint64_t sysenter_cs, sysenter_esp, sysenter_eip;
    uint64_t tsc_offset;        /* the guest's TSC: the computer's plus this */
    uint64_t cpl;               /* the privilege level it runs at */
};

/* rat_hvm_run.regs, in the processor's order */
enum { RAT_HVM_RAX, RAT_HVM_RCX, RAT_HVM_RDX, RAT_HVM_RBX, RAT_HVM_RSP, RAT_HVM_RBP, RAT_HVM_RSI,
       RAT_HVM_RDI, RAT_HVM_R8, RAT_HVM_R9, RAT_HVM_R10, RAT_HVM_R11, RAT_HVM_R12, RAT_HVM_R13,
       RAT_HVM_R14, RAT_HVM_R15 };

/* Everything RUN takes and gives. Keep one per processor, from one RUN to
   the next: the registers live here. */
struct rat_hvm_run {
    /* In and out. */
    uint64_t regs[16];
    uint64_t rip, rflags;
    uint64_t cr8;               /* the task priority, 0-15 */
    uint64_t event;             /* RAT_HVM_EVENT(...): an NMI or exception to
                                   enter the guest with; 0 once it has */
    uint32_t irq;               /* RAT_HVM_IRQ | vector: an interrupt, taken as
                                   soon as the guest allows (its IF, cr8);
                                   0 once it was */
    /* Out. */
    uint32_t exit;              /* RAT_HVM_EXIT_* */
    uint64_t next_rip;          /* after the instruction it stopped at: to go
                                   on there, set rip to it (0: not known) */
    uint64_t address;           /* IO: the port. MEMORY: the guest-physical
                                   address. MSR: its number */
    uint32_t access;            /* RAT_HVM_ACCESS_* */
    uint32_t size;              /* IO: 1, 2 or 4 bytes */
    uint32_t instruction;       /* INSTRUCTION: RAT_HVM_I_* */
    uint32_t byte_count;        /* MEMORY: of the instruction, in bytes[], if
                                   the processor gives them (0: read them from
                                   the guest's memory) */
    uint8_t bytes[16];
};

#define RAT_HVM_IRQ 0x100u
/* type: 2 an NMI, 3 an exception (has_code: it pushes the error code) */
#define RAT_HVM_EVENT(vector, type, has_code, code) \
    ((uint64_t)(vector) | (uint64_t)(type) << 8 | (uint64_t)((has_code) != 0) << 11 | \
     1ull << 31 | (uint64_t)(code) << 32)
#define RAT_HVM_EVENT_NMI       2
#define RAT_HVM_EVENT_EXCEPTION 3

/* Why the guest stopped. The registers are those before the instruction. */
#define RAT_HVM_EXIT_IO          1  /* in, out: regs[RAX] has or gets the value */
#define RAT_HVM_EXIT_MEMORY      2  /* touched what is no memory of its (a device's),
                                       or wrote to a read-only piece */
#define RAT_HVM_EXIT_MSR         3  /* rdmsr, wrmsr (edx:eax) */
#define RAT_HVM_EXIT_CPUID       4
#define RAT_HVM_EXIT_HALT        5  /* hlt: waits for an interrupt */
#define RAT_HVM_EXIT_HYPERCALL   6  /* vmmcall; Intel: vmcall */
#define RAT_HVM_EXIT_INSTRUCTION 7  /* another one it may not run itself */
#define RAT_HVM_EXIT_SHUTDOWN    8  /* a triple fault: the computer would reset */
#define RAT_HVM_EXIT_INTERRUPTED 9  /* a signal for this thread, or KICK */
#define RAT_HVM_EXIT_INVALID     10 /* the processor refuses this state */
#define RAT_HVM_EXIT_NO_MEMORY   11 /* none left for a page it touched */

#define RAT_HVM_ACCESS_WRITE  1     /* out, wrmsr, a write (else in, a read) */
#define RAT_HVM_ACCESS_FETCH  2     /* MEMORY: it wanted to run code there */
#define RAT_HVM_ACCESS_TABLES 4     /* MEMORY: its page tables lie there */
#define RAT_HVM_ACCESS_STRING 8     /* IO: ins, outs: the value is in memory */
#define RAT_HVM_ACCESS_REPEAT 16    /* IO: with rep */

#define RAT_HVM_I_OTHER   0         /* the SVM or VMX ones, skinit, Intel: a
                                       task switch: no such thing here */
#define RAT_HVM_I_INVD    1
#define RAT_HVM_I_WBINVD  2
#define RAT_HVM_I_MONITOR 3
#define RAT_HVM_I_MWAIT   4
#define RAT_HVM_I_XSETBV  5
#define RAT_HVM_I_RDPMC   6
#define RAT_HVM_I_RDTSCP  7         /* (Intel: the guest gets a #UD at once) */
