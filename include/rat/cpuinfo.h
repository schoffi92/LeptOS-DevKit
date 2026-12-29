#pragma once

#include <stdint.h>

/*
 * SYS_CPUINFO: the processors (docs/smp.md). cpuinfo(index, &rat_cpu)
 * fills in processor `index` (0 is the one the system booted on) and
 * returns 0; RAT_ENOENT past the last one the firmware lists. Anyone may
 * ask: /proc/cpuinfo and sysconf(_SC_NPROCESSORS_*) come from here.
 */
struct rat_cpu {
    uint32_t index;
    uint32_t apic_id;           /* its local APIC's ID */
    uint32_t online;            /* 1: running (started, set up) */
    uint32_t count;             /* how many the firmware lists (enabled) */
    uint32_t count_online;      /* how many are running */
    uint32_t family, model, stepping;
    uint64_t apic_timer_hz;     /* its local APIC timer's input clock; 0: unknown */
    uint64_t ticks;             /* its timer ticks since it began running tasks */
    uint64_t idle_ticks;        /* of those, the ones that found it idle: its
                                   busy share between two calls is
                                   1 - (idle difference) / (ticks difference) */
    char vendor[16];            /* "GenuineIntel", "AuthenticAMD" */
    char brand[48];             /* CPUID's brand string; "" if none */
    /* Interrupts it took (docs/interrupts.md): devices', and the other
       processors' asking it to look at its run queue or drop a page
       translation. */
    uint64_t irqs;
    uint64_t resched_ipis;
    uint64_t flush_ipis;
    /* Its time stamp counter (TSC), against CPU 0's: how far ahead it is,
       in ns (measured as it started; 0 for CPU 0), and how sure that is
       (the fastest round trip of the measuring, ns). */
    int64_t tsc_offset_ns;
    uint64_t tsc_error_ns;
    uint64_t tsc_hz;            /* the TSC's rate (measured on CPU 0); 0: unknown */
    uint32_t tsc_invariant;     /* 1: it keeps its rate in every power state */
    uint32_t joined;            /* 1: it runs tasks */
};

/*
 * SYS_IRQINFO: the interrupts in use. irqinfo(index, &rat_irq) fills in
 * the index-th and returns 0; RAT_ENOENT past the last. Anyone may ask:
 * /proc/interrupts comes from here.
 */
#define RAT_IRQ_PIC   0         /* a line of the 8259 PIC: always to CPU 0 */
#define RAT_IRQ_MSI   1         /* a device's message: to the processor `cpu` */
#define RAT_IRQ_LOCAL 2         /* from CPU 0's own local APIC (its timer) */
#define RAT_IRQ_CPUS  32

struct rat_irq {
    uint32_t irq;               /* 0..15 PIC lines, 16..31 MSIs (irq.h) */
    uint32_t vector;
    uint32_t kind;              /* RAT_IRQ_* */
    uint32_t cpu;               /* the processor it is sent to */
    char name[32];              /* who it is for: drivers, "timer" */
    uint64_t counts[RAT_IRQ_CPUS];      /* how many came, on each processor */
};
