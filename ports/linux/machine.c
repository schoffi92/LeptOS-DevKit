/*
 * machine.c: the guest: its memory, its one processor, and what the
 * processor cannot do alone (docs/virtual-machines.md, <hvm.h>). Threads:
 * the processor's (whoever calls machine_run), an alarm clock that gets it
 * back when a timer interrupt is due, and one for each device (virtio.c).
 */
#include <errno.h>
#include <hvm.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "guest.h"
#include "virtio.h"

#define MIB_DEFAULT 1024u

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
    return (uint32_t)((unsigned __int128)c * 1000000u / t);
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
            fprintf(stderr, "\r\nlinux: ins or outs at port %lx\r\n", (unsigned long)r->address);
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
        fprintf(stderr, "\r\nlinux: a triple fault at %lx\r\n", (unsigned long)r->rip);
        return -1;
    case RAT_HVM_EXIT_MEMORY:
        fprintf(stderr, "\r\nlinux: nothing at address %lx (rip %lx)\r\n", (unsigned long)r->address,
               (unsigned long)r->rip);
        return -1;
    case RAT_HVM_EXIT_NO_MEMORY:
        fprintf(stderr, "\r\nlinux: LeptOS has no memory left\r\n");
        return -1;
    default:
        fprintf(stderr, "\r\nlinux: stopped, reason %u, rip %lx\r\n", r->exit, (unsigned long)r->rip);
        return -1;
    }
}

/* The guest until its end: 0 when it asked for a reset (or machine_kill). */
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
            perror("linux: hvm_run");
            return -1;
        }
        if (vector >= 0 && !r->irq)
            pic_taken();                            /* before what it did next */
        halt = r->exit == RAT_HVM_EXIT_HALT;
        if (answer(r) != 0)
            return -1;
        if (guest_over)
            return 0;
    }
}

/* ---- Starting --------------------------------------------------------------------- */

static struct rat_hvm_run run;

int machine_make(struct machine *m)
{
    struct rat_hvm_info info = { .state = RAT_HVM_NO_CPU };
    static const char *const reason[] = {
        "", "its processor has neither AMD's SVM nor Intel's VT-x", "LeptOS uses Intel's VT-x only since 2027.1",
        "it is turned off in the firmware's setup (often called \"SVM Mode\", \"AMD-V\" or \"Intel Virtualization Technology\")",
        "its processor is too old (no nested paging)", "LeptOS was started with the option nosvm or novmx",
        "not every processor could switch it on", "there was no memory for it",
    };
    uint64_t max = 0;
    hvm_info(&info);
    if (info.state != RAT_HVM_READY) {
        fprintf(stderr, "linux: this computer cannot run virtual machines: %s\n",
                info.state < sizeof reason / sizeof *reason ? reason[info.state] : "for a reason this program does not know");
        return -1;
    }
    if (hvm_create(&max) != 0) {
        if (errno == EPERM)
            fprintf(stderr, "linux: you may not have virtual machines yet. An administrator can allow it:\n"
                            "    sudo usermod -v %s\n", getenv("USER") ? getenv("USER") : "YOUR-NAME");
        else
            fprintf(stderr, "linux: no virtual machine: %s\n", strerror(errno));
        return -1;
    }
    unsigned most = (unsigned)(max >> 20 < 3072 ? max >> 20 : 3072), mib = m->mib ? m->mib : MIB_DEFAULT;
    if (mib > most) {
        if (m->mib) fprintf(stderr, "linux: %u MiB is more than is allowed: %u (/etc/virt.conf)\n", mib, most);
        mib = most;
    }
    if (mib < 64) {
        fprintf(stderr, "linux: Linux needs 64 MiB of memory at least\n");
        return -1;
    }
    uint8_t *ram = hvm_memory(0, (size_t)mib << 20, 0);
    if (!ram || hvm_cpu_add() != 0) {
        fprintf(stderr, "linux: no %u MiB of memory for Linux: %s\n", mib, strerror(errno));
        return -1;
    }
    virtio_memory(ram, (uint64_t)mib << 20);

    /* What there is not (APIC, ACPI), Linux need not look for. */
    char cmdline[512];
    snprintf(cmdline, sizeof cmdline,
             "console=ttyS0 reboot=k panic=-1 acpi=off noapic nolapic pci=conf1 "
             "tsc=reliable tsc_early_khz=%u no_timer_check rdinit=/init%s", tsc_khz(), show_messages ? " earlyprintk=serial,ttyS0" : " quiet");
    struct kernel k;
    if (load_linux(ram, (uint64_t)mib << 20, m->kernel, m->initrd, cmdline, &k) != 0)
        return -1;

    hvm_get_state(0, &state);
    hvm_long_mode(&state, k.tables);
    state.tsc_offset = -rdtsc();
    hvm_set_state(0, &state);
    run.rip = k.entry;
    run.rflags = 2;
    run.regs[RAT_HVM_RSI] = k.params;
    devices_init();
    return 0;
}

int machine_run(void)
{
    pthread_t t;
    if (pthread_create(&t, NULL, clock_thread, NULL) != 0) {
        fprintf(stderr, "linux: no threads\r\n");
        return -1;
    }
    return processor(&run);
}

void machine_wake(void)
{
    pthread_mutex_lock(&lock);
    wake();
    pthread_mutex_unlock(&lock);
}

void machine_kill(void)
{
    pthread_mutex_lock(&lock);
    leave = 1;
    wake();
    pthread_mutex_unlock(&lock);
}
