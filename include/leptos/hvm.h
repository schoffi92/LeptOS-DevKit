#ifndef _HVM_H
#define _HVM_H

/*
 * <hvm.h>: virtual machines run by the processor (LeptOS's own;
 * docs/virtual-machines.md). A process has one guest: memory, processors,
 * and what happens on them. The records and numbers are in <rat/hvm.h>.
 *
 * The functions return 0 (or what is said), or -1 with errno:
 *   ENXIO   this computer cannot run guests: hvm_info says why
 *   EPERM   the user is not in the group virt
 *   EBUSY   another thread is running that processor
 *   ENOENT  no guest, no such processor (or virtd does not run)
 */

#include <stddef.h>
#include <stdint.h>
#include <rat/hvm.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Can guests run here? 0 also when not: info->state says it. */
int hvm_info(struct rat_hvm_info *info);

/* The guest. *max (or NULL): the most memory it may have. */
int hvm_create(uint64_t *max);
int hvm_destroy(void);

/* Zeroed memory at the guest-physical address `guest`, whole pages. Where
   the program finds it; NULL on an error (ENOMEM: past the limit). */
void *hvm_memory(uint64_t guest, size_t size, int readonly);

/* One more processor: its number. */
int hvm_cpu_add(void);
int hvm_get_state(int cpu, struct rat_hvm_state *state);
int hvm_set_state(int cpu, const struct rat_hvm_state *state);

/* Be that processor until the guest needs the program (run->exit). */
int hvm_run(int cpu, struct rat_hvm_run *run);
/* Its hvm_run, now or the next, returns with RAT_HVM_EXIT_INTERRUPTED. */
int hvm_kick(int cpu);

/* ---- Help with the usual ------------------------------------------------- */

/* state: 64-bit mode at once, flat segments (code 0x10, data 0x18: the
   guest needs a GDT with them before it loads one or takes an interrupt),
   paging on with the page tables at guest-physical cr3. */
void hvm_long_mode(struct rat_hvm_state *state, uint64_t cr3);

/* Answer RAT_HVM_EXIT_CPUID as this processor does, without what a guest
   does not have here: SVM or VT-x, the local APIC, xsave and AVX, performance
   counters... run goes on after the instruction. Change regs afterwards to
   say something else. */
void hvm_cpuid(struct rat_hvm_run *run, int cpu, int cpu_count);

/* Enter the guest with an exception next (13, #GP: with the code 0). */
void hvm_exception(struct rat_hvm_run *run, int vector, int has_code, uint32_t code);

#ifdef __cplusplus
}
#endif

#endif
