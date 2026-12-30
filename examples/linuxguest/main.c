/*
 * linuxguest: boots Linux in a virtual machine on LeptOS, with the
 * terminal as its serial console. An example of <hvm.h>
 * (docs/virtual-machines.md): one processor, no disk, no network.
 *
 *   linuxguest [-m MiB] [-i INITRD] [-a "MORE OPTIONS"] KERNEL
 *
 * Three threads: the guest's processor (main), the keyboard's, and an alarm
 * clock that gets the processor back when a timer interrupt is due.
 */

#include <errno.h>
#include <hvm.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "guest.h"

#define ESCAPE 1                /* Ctrl+A, then x: leave */

/* ---- Waking the processor --------------------------------------------------- */

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t halted = PTHREAD_COND_INITIALIZER, alarm_set = PTHREAD_COND_INITIALIZER;
static int woken, leave;
static uint64_t alarm_at = UINT64_MAX;

static void wake(void)          /* with the lock */
{
    woken = 1;
    pthread_cond_signal(&halted);
    hvm_kick(0);
}

/* Wait for the condition until `at` in now_ns's time. */
static void wait_until(pthread_cond_t *c, uint64_t at)
{
    if (at == UINT64_MAX) {
        pthread_cond_wait(c, &lock);
        return;
    }
    uint64_t now = now_ns();
    if (at <= now)
        return;
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    uint64_t ns = (uint64_t)t.tv_nsec + (at - now);
    t.tv_sec += (time_t)(ns / 1000000000u);
    t.tv_nsec = (long)(ns % 1000000000u);
    pthread_cond_timedwait(c, &lock, &t);
}

static void *clock_thread(void *unused)
{
    pthread_mutex_lock(&lock);
    for (;;) {
        if (alarm_at <= now_ns()) {
            alarm_at = UINT64_MAX;
            wake();
        }
        wait_until(&alarm_set, alarm_at);
    }
    return unused;
}

static void *keyboard_thread(void *unused)
{
    static int escaped;
    char c[64];
    ssize_t n;
    while ((n = read(0, c, sizeof c)) > 0) {
        for (ssize_t i = 0; i < n; i++) {
            if (!escaped && c[i] == ESCAPE) {
                escaped = 1;
                continue;
            }
            if (escaped && c[i] == 'x') {
                pthread_mutex_lock(&lock);
                leave = 1;
                wake();
                pthread_mutex_unlock(&lock);
            }
            escaped = 0;
            while (!serial_type((uint8_t)c[i]))
                usleep(10000);
        }
        pthread_mutex_lock(&lock);
        wake();
        pthread_mutex_unlock(&lock);
    }
    return unused;
}

/* ---- What the guest needs the program for --------------------------------------- */

static struct rat_hvm_state state;

static uint64_t rdtsc(void)
{
    uint32_t a, d;
    __asm__ volatile("rdtsc" : "=a"(a), "=d"(d));
    return (uint64_t)d << 32 | a;
}

static uint32_t tsc_khz(void)
{
    uint64_t t = now_ns(), c = rdtsc();
    usleep(200000);
    c = rdtsc() - c;
    t = now_ns() - t;
    return (uint32_t)muldiv(c, 1000000u, t);
}

/* 0, or -1: no such register. */
static int msr(uint32_t number, int write, uint64_t *v)
{
    switch (number) {
    case 0xC0000080:                                /* EFER */
        hvm_get_state(0, &state);
        if (!write) {
            *v = state.efer;
            return 0;
        }
        if (*v & ~0xD01ull)                         /* SCE, LME, LMA, NXE */
            return -1;
        state.efer = (*v & ~0x400ull) | (state.efer & 0x400);
        return hvm_set_state(0, &state);
    case 0x10:                                      /* the time stamp counter */
        hvm_get_state(0, &state);
        if (!write) {
            *v = rdtsc() + state.tsc_offset;
            return 0;
        }
        state.tsc_offset = *v - rdtsc();
        return hvm_set_state(0, &state);
    }
    /* What Linux looks at without asking first: the APIC's base, the
       microcode's number, debugging, Intel's MISC_ENABLE and AMD's own. */
    if (number == 0x1B || number == 0x8B || number == 0x1D9 || number == 0x17 ||
        number == 0x1A0 ||
        number >> 16 == 0xC001) {
        if (!write)
            *v = 0;
        return 0;
    }
    return -1;
}

static int answer(struct rat_hvm_run *r)
{
    switch (r->exit) {
    case RAT_HVM_EXIT_IO:
        if (r->access & RAT_HVM_ACCESS_STRING) {
            printf("\r\nlinuxguest: ins or outs at port %lx\r\n", (unsigned long)r->address);
            return -1;
        }
        if (r->access & RAT_HVM_ACCESS_WRITE) {
            port_write((unsigned)r->address, r->size, (uint32_t)r->regs[RAT_HVM_RAX]);
        } else {
            uint64_t mask = r->size == 1 ? 0xFF : r->size == 2 ? 0xFFFF : ~0ull;
            r->regs[RAT_HVM_RAX] = (r->regs[RAT_HVM_RAX] & ~mask) | port_read((unsigned)r->address, r->size);
        }
        r->rip = r->next_rip;
        return 0;
    case RAT_HVM_EXIT_CPUID:
        hvm_cpuid(r, 0, 1);
        return 0;
    case RAT_HVM_EXIT_MSR: {
        int write = r->access & RAT_HVM_ACCESS_WRITE;
        uint64_t v = r->regs[RAT_HVM_RDX] << 32 | (uint32_t)r->regs[RAT_HVM_RAX];
        if (msr((uint32_t)r->address, write, &v) != 0) {
            hvm_exception(r, 13, 1, 0);
            return 0;
        }
        if (!write) {
            r->regs[RAT_HVM_RAX] = (uint32_t)v;
            r->regs[RAT_HVM_RDX] = v >> 32;
        }
        r->rip = r->next_rip;
        return 0;
    }
    case RAT_HVM_EXIT_INSTRUCTION:
        if (r->instruction == RAT_HVM_I_WBINVD || r->instruction == RAT_HVM_I_INVD)
            r->rip = r->next_rip;                   /* the caches are the computer's */
        else
            hvm_exception(r, 6, 0, 0);
        return 0;
    case RAT_HVM_EXIT_HYPERCALL:
        hvm_exception(r, 6, 0, 0);
        return 0;
    case RAT_HVM_EXIT_HALT:
        r->rip = r->next_rip;
        return 0;
    case RAT_HVM_EXIT_INTERRUPTED:
        return 0;
    case RAT_HVM_EXIT_SHUTDOWN:
        printf("\r\nlinuxguest: a triple fault at %lx\r\n", (unsigned long)r->rip);
        return -1;
    case RAT_HVM_EXIT_MEMORY:
        printf("\r\nlinuxguest: nothing at address %lx (rip %lx)\r\n", (unsigned long)r->address,
               (unsigned long)r->rip);
        return -1;
    case RAT_HVM_EXIT_NO_MEMORY:
        printf("\r\nlinuxguest: LeptOS has no memory left\r\n");
        return -1;
    default:
        printf("\r\nlinuxguest: stopped, reason %u, rip %lx\r\n", r->exit, (unsigned long)r->rip);
        return -1;
    }
}

/* The guest until its end: 0 when it asked for a reset (or Ctrl+A x). */
static int processor(struct rat_hvm_run *r)
{
    int halt = 0;
    for (;;) {
        uint64_t next = devices_tick(halt);
        int vector = pic_pending();
        r->irq = vector < 0 ? 0 : RAT_HVM_IRQ | (unsigned)vector;

        pthread_mutex_lock(&lock);
        while (halt && vector < 0 && !woken && next > now_ns())
            wait_until(&halted, next);
        int look = woken || (halt && vector < 0);   /* something happened */
        woken = 0;
        if (alarm_at != next) {
            alarm_at = next;
            pthread_cond_signal(&alarm_set);
        }
        int stop = leave;
        pthread_mutex_unlock(&lock);
        if (stop)
            return 0;
        if (look)
            continue;
        halt = 0;

        if (hvm_run(0, r) != 0) {
            perror("linuxguest: hvm_run");
            return 1;
        }
        if (vector >= 0 && !r->irq)
            pic_taken();                            /* before what it did next */
        halt = r->exit == RAT_HVM_EXIT_HALT;
        if (answer(r) != 0)
            return 1;
        if (guest_over)
            return 0;
    }
}

/* ---- Starting --------------------------------------------------------------------- */

static struct termios saved;
static int is_terminal;

static void restore(void)
{
    if (is_terminal)
        tcsetattr(0, TCSANOW, &saved);
}

int main(int argc, char **argv)
{
    unsigned long mib = 256;
    const char *initrd = NULL, *more = "";
    int c;
    while ((c = getopt(argc, argv, "m:i:a:")) != -1) {
        if (c == 'm')
            mib = strtoul(optarg, NULL, 10);
        else if (c == 'i')
            initrd = optarg;
        else if (c == 'a')
            more = optarg;
        else
            optind = argc;
    }
    if (optind != argc - 1 || mib < 32 || mib > 3072) {
        fprintf(stderr, "usage: linuxguest [-m MiB (32-3072)] [-i initrd] [-a \"kernel options\"] kernel\n");
        return 2;
    }

    struct rat_hvm_info info;
    uint64_t max = 0;
    hvm_info(&info);
    if (info.state != RAT_HVM_READY) {
        fprintf(stderr, "linuxguest: this computer cannot run guests (reason %u, <rat/hvm.h>)\n", info.state);
        return 1;
    }
    if (hvm_create(&max) != 0 || hvm_cpu_add() != 0) {
        fprintf(stderr, "linuxguest: no guest: %s%s\n", strerror(errno),
                errno == EPERM ? " (you are not in the group virt: usermod -v NAME, as root)" : "");
        return 1;
    }
    uint8_t *ram = hvm_memory(0, mib << 20, 0);
    if (!ram) {
        fprintf(stderr, "linuxguest: no %lu MiB for the guest (%lu allowed): %s\n", mib,
                (unsigned long)(max >> 20), strerror(errno));
        return 1;
    }

    /* What there is not (APIC, ACPI, PCI), Linux need not look for. */
    char cmdline[2048];
    snprintf(cmdline, sizeof cmdline,
             "console=ttyS0 earlyprintk=serial,ttyS0 reboot=k panic=1 acpi=off noapic nolapic pci=off "
             "tsc=reliable tsc_early_khz=%u no_timer_check i8042.noaux %s", tsc_khz(), more);
    struct kernel k;
    if (load_linux(ram, (uint64_t)mib << 20, argv[optind], initrd, cmdline, &k) != 0)
        return 1;

    hvm_get_state(0, &state);
    hvm_long_mode(&state, k.tables);
    state.tsc_offset = -rdtsc();
    hvm_set_state(0, &state);
    static struct rat_hvm_run run;
    run.rip = k.entry;
    run.rflags = 2;
    run.regs[RAT_HVM_RSI] = k.params;
    devices_init();

    is_terminal = isatty(0) && tcgetattr(0, &saved) == 0;
    if (is_terminal) {
        struct termios raw = saved;
        cfmakeraw(&raw);
        tcsetattr(0, TCSANOW, &raw);
        atexit(restore);
        printf("linuxguest: Ctrl+A x leaves\r\n");
    }
    fflush(stdout);
    pthread_t t;
    if (pthread_create(&t, NULL, clock_thread, NULL) != 0 ||
        pthread_create(&t, NULL, keyboard_thread, NULL) != 0) {
        fprintf(stderr, "linuxguest: no threads\r\n");
        return 1;
    }
    int r = processor(&run);
    printf("\r\nlinuxguest: the guest is over\r\n");
    return r;
}
