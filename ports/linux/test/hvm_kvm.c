/*
 * hvm_kvm.c - <hvm.h> on Linux's KVM, for the tests: the port's own code
 * runs there with a guest that is real. Only what the port uses. The MSRs that
 * LeptOS keeps itself (docs/virtual-machines.md) KVM keeps here; the others
 * go to the port, as they do on LeptOS.
 */
#include <errno.h>
#include <fcntl.h>
#include <hvm.h>
#include <linux/kvm.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

static int kvm = -1, vm = -1, cpu = -1;
static struct kvm_run *k;
static pthread_t runner;
static int kicked, running, pending_io, pending_msr, fault;

static void nothing(int s) { (void)s; }

int hvm_info(struct rat_hvm_info *i)
{
    memset(i, 0, sizeof *i);
    kvm = open("/dev/kvm", O_RDWR | O_CLOEXEC);
    i->state = kvm < 0 ? RAT_HVM_NO_CPU : RAT_HVM_READY;
    return 0;
}
int hvm_create(uint64_t *max)
{
    *max = 256u << 20;
    vm = ioctl(kvm, KVM_CREATE_VM, 0);
    if (vm < 0) return -1;
    static uint8_t yes[1] = { 0xFF }, bases[1] = { 0x07 }, sysenter[1] = { 0x70 }, pat[1] = { 0x80 };
    struct kvm_enable_cap c = { .cap = KVM_CAP_X86_USER_SPACE_MSR,
                                .args = { KVM_MSR_EXIT_REASON_FILTER | KVM_MSR_EXIT_REASON_UNKNOWN | KVM_MSR_EXIT_REASON_INVAL } };
    struct kvm_msr_filter f = { .flags = KVM_MSR_FILTER_DEFAULT_DENY, .ranges = {
        { 3, 5, 0xC0000080, yes }, { 3, 3, 0xC0000100, bases }, { 3, 8, 0x170, sysenter }, { 3, 8, 0x270, pat } } };
    if (ioctl(vm, KVM_ENABLE_CAP, &c) != 0 || ioctl(vm, KVM_X86_SET_MSR_FILTER, &f) != 0) { perror("MSR filter"); return -1; }
    return 0;
}
void *hvm_memory(uint64_t guest, size_t size, int readonly)
{
    (void)readonly;
    void *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    struct kvm_userspace_memory_region r = { .guest_phys_addr = guest, .memory_size = size, .userspace_addr = (uintptr_t)p };
    ioctl(vm, KVM_SET_TSS_ADDR, 0xFFFBD000);
    return p == MAP_FAILED || ioctl(vm, KVM_SET_USER_MEMORY_REGION, &r) != 0 ? NULL : p;
}
int hvm_cpu_add(void)
{
    static struct { struct kvm_cpuid2 c; struct kvm_cpuid_entry2 e[128]; } id = { .c.nent = 128 };
    cpu = ioctl(vm, KVM_CREATE_VCPU, 0);
    if (cpu < 0) return -1;
    k = mmap(NULL, (size_t)ioctl(kvm, KVM_GET_VCPU_MMAP_SIZE, 0), PROT_READ | PROT_WRITE, MAP_SHARED, cpu, 0);
    if (ioctl(kvm, KVM_GET_SUPPORTED_CPUID, &id) != 0) return -1;
    for (unsigned i = 0; i < id.c.nent; i++) {      /* as hvm_cpuid: no APIC, xsave, AVX, SVM */
        struct kvm_cpuid_entry2 *e = &id.e[i];
        if (e->function == 1) { e->edx &= ~(1u << 9); e->ecx &= ~(1u << 21 | 1u << 24 | 1u << 26 | 1u << 27 | 1u << 28 | 1u << 12 | 1u << 29); }
        if (e->function == 0x80000001) { e->edx &= ~(1u << 9); e->ecx &= ~(1u << 2 | 1u << 3); }
        if (e->function == 7 || e->function == 0xD || (e->function >> 8) == 0x400000) e->eax = e->ebx = e->ecx = e->edx = 0;
    }
    struct sigaction a = { .sa_handler = nothing };
    sigaction(SIGUSR2, &a, NULL);
    return ioctl(cpu, KVM_SET_CPUID2, &id) == 0 ? 0 : -1;
}
int hvm_get_state(int c, struct rat_hvm_state *s) { (void)c; memset(s, 0, sizeof *s); return 0; }
int hvm_set_state(int c, const struct rat_hvm_state *s)
{
    (void)c;
    struct kvm_sregs r;
    if (ioctl(cpu, KVM_GET_SREGS, &r) != 0) return -1;
    struct kvm_segment d = { .limit = 0xFFFFFFFF, .selector = 0x18, .type = 3, .present = 1, .db = 1, .s = 1, .g = 1 };
    r.ds = r.es = r.fs = r.gs = r.ss = d;
    d.selector = 0x10; d.type = 11; d.db = 0; d.l = 1;
    r.cs = d;
    r.cr3 = s->cr3; r.cr0 = 0x80050033; r.cr4 = 0x620; r.efer = 0x500;
    return ioctl(cpu, KVM_SET_SREGS, &r);
}
void hvm_long_mode(struct rat_hvm_state *s, uint64_t cr3) { s->cr3 = cr3; }
void hvm_cpuid(struct rat_hvm_run *r, int c, int n) { (void)r; (void)c; (void)n; }
void hvm_exception(struct rat_hvm_run *r, int v, int has, uint32_t code)
{
    (void)r; (void)has; (void)code;
    if (pending_msr && v == 13) fault = 1; else fprintf(stderr, "exception %d?\n", v);
}

int hvm_kick(int c)
{
    (void)c;
    __atomic_store_n(&kicked, 1, __ATOMIC_SEQ_CST);
    if (k) k->immediate_exit = 1;
    if (__atomic_load_n(&running, __ATOMIC_SEQ_CST)) pthread_kill(runner, SIGUSR2);
    return 0;
}

int hvm_run(int c, struct rat_hvm_run *r)
{
    static int begun;
    (void)c;
    runner = pthread_self();
    if (!begun) {
        struct kvm_regs g = { .rip = r->rip, .rflags = r->rflags, .rsi = r->regs[RAT_HVM_RSI] };
        ioctl(cpu, KVM_SET_REGS, &g);
        begun = 1;
    }
    uint8_t *data = (uint8_t *)k + k->io.data_offset;
    if (pending_io) { uint32_t v = (uint32_t)r->regs[RAT_HVM_RAX]; memcpy(data, &v, k->io.size); pending_io = 0; }
    if (pending_msr) {
        k->msr.error = (uint8_t)fault;
        k->msr.data = r->regs[RAT_HVM_RDX] << 32 | (uint32_t)r->regs[RAT_HVM_RAX];
        pending_msr = fault = 0;
    }
    r->rip = r->next_rip = 0;
    for (;;) {
        /* KVM finishes an instruction (in, out) when it runs next: only then can it take one. */
        if (r->irq && k->ready_for_interrupt_injection && k->if_flag) {
            struct kvm_interrupt i = { r->irq & 0xFF };
            if (ioctl(cpu, KVM_INTERRUPT, &i) == 0) r->irq = 0;
        }
        k->request_interrupt_window = r->irq != 0;
        __atomic_store_n(&running, 1, __ATOMIC_SEQ_CST);
        int e = ioctl(cpu, KVM_RUN, 0);
        __atomic_store_n(&running, 0, __ATOMIC_SEQ_CST);
        if (e != 0) {
            if (errno != EINTR) return -1;
            k->immediate_exit = 0;
            __atomic_store_n(&kicked, 0, __ATOMIC_SEQ_CST);
            r->exit = RAT_HVM_EXIT_INTERRUPTED;
            return 0;
        }
        switch (k->exit_reason) {
        case KVM_EXIT_IRQ_WINDOW_OPEN: continue;
        case KVM_EXIT_HLT: r->exit = RAT_HVM_EXIT_HALT; return 0;
        case KVM_EXIT_IO:
            data = (uint8_t *)k + k->io.data_offset;
            r->exit = RAT_HVM_EXIT_IO;
            r->address = k->io.port;
            r->size = k->io.size;
            r->access = k->io.direction == KVM_EXIT_IO_OUT ? RAT_HVM_ACCESS_WRITE : 0;
            if (k->io.count != 1) r->access |= RAT_HVM_ACCESS_STRING;
            r->regs[RAT_HVM_RAX] = 0;
            if (r->access & RAT_HVM_ACCESS_WRITE) memcpy(&r->regs[RAT_HVM_RAX], data, r->size); else pending_io = 1;
            return 0;
        case KVM_EXIT_X86_RDMSR: case KVM_EXIT_X86_WRMSR:
            r->exit = RAT_HVM_EXIT_MSR;
            r->address = k->msr.index;
            r->access = k->exit_reason == KVM_EXIT_X86_WRMSR ? RAT_HVM_ACCESS_WRITE : 0;
            r->regs[RAT_HVM_RAX] = (uint32_t)k->msr.data;
            r->regs[RAT_HVM_RDX] = k->msr.data >> 32;
            pending_msr = 1;
            if (getenv("HVM_TRACE")) fprintf(stderr, "[msr %x %s]\n", k->msr.index, r->access ? "write" : "read");
            return 0;
        case KVM_EXIT_SHUTDOWN: r->exit = RAT_HVM_EXIT_SHUTDOWN; return 0;
        case KVM_EXIT_MMIO: r->exit = RAT_HVM_EXIT_MEMORY; r->address = k->mmio.phys_addr; return 0;
        default: fprintf(stderr, "kvm: exit %u\n", k->exit_reason); r->exit = RAT_HVM_EXIT_INVALID; return 0;
        }
    }
}
