# Virtual machines

LeptOS has the building blocks for programs that run another operating
system as a guest. The processor runs the guest itself, with AMD's SVM or
Intel's VT-x, and nested paging. Programs that use this, and the systems they
run, are not part of LeptOS.

The kernel gives a program three things: memory for a guest, processors
for it, and the reason each time the guest does something the program must
see to. Everything else a computer has (a serial port, a disk, a timer, an
interrupt controller) is the program's to play.

## Can this computer do it?

The kernel says so as it starts, and `/proc/cpuinfo` has a
`virtualization` line for each processor. The Hardware Report has more.

| What it says | What to do |
|---|---|
| `AMD SVM revision 1 with nested paging, ...`, `Intel VT-x revision ...` | nothing: it works |
| `... is turned off in the firmware's setup` | turn it on there; it is often called "SVM Mode" or "AMD-V", on Intel "Intel Virtualization Technology" or "VT-x" |
| `the processor has neither AMD SVM nor Intel VT-x` | not possible on this computer |
| `... is too old here: no nested paging` | not possible on this computer: Intel's processors can do it since the first Core i3, i5 and i7 of 2010 (EPT and "unrestricted guests") |
| `... is turned off (nosvm, novmx)` | start without that kernel option |

Safe mode leaves it as it is; `nosvm` and `novmx`, which do the same, are
there for a computer that does not start with it on.

## Who may have one, and how large

Only members of the group `virt`. Nobody is in it at first, not even the
administrator:

```
sudo usermod -v jack        jack may have virtual machines
sudo usermod -V jack        not any more
```

`/etc/virt.conf` says how much memory guests may have, as a fraction or a
percentage of the computer's:

```
guest_memory=1/3            the most one guest may have
all_guests=1/2              the most all guests together may have
```

Both count from the next guest on; nothing has to be restarted. Without
the file, or with a value that makes no sense (`virtd` notes it in the
log), the values above are used. A tenth of the memory is never given to
guests. A limit counts the memory a guest was given, whether it uses it or
not.

`virtd`, a root service, reads both files whenever a program asks for a
guest. The kernel does not know the groups in `/etc/group`; it refuses a
guest to any process `virtd` did not grant one. A grant is for one process
and one guest. Root is refused too, unless it is in the group; but root
can grant itself a guest, as the boot test does.

## For programs

`SYS_HVM` (`<rat/hvm.h>`) with `RAT_HVM_INFO` fills in a
`struct rat_hvm_info`: `state` is `RAT_HVM_READY` or the reason guests
cannot run. Anyone may ask. A program built for a newer LeptOS gets
`RAT_EINVAL` for an operation this one does not know.

A program asks `virtd` (`<rat/virt.h>`; `sys_hvm_ask` in `rat.h`), then
makes its guest with `RAT_HVM_CREATE`. A process has one guest at most; a
program that wants two starts a second process. The guest ends with its
process or with exec, and a forked child does not have it.

`RAT_HVM_MEMORY` gives the guest zeroed memory at a guest-physical
address, in up to 16 pieces. The program finds the same memory at the
address it gets back. A page costs memory from its first use, by either
side. A piece can be read-only for the guest. `munmap`, `mprotect` and
`mmap` over it are refused: it goes with the guest.

### Processors

`RAT_HVM_CPU_ADD` gives the guest a processor, up to 16, in the state
after a reset: real mode, at `FFFF:FFF0`. A thread becomes that processor
with `RAT_HVM_RUN`; for several, use a thread for each. The guest runs at
full speed until it does something that is not its own:

| `run.exit` | The guest ... | The program |
|---|---|---|
| `IO` | used a port | plays the device; for `in`, puts the value in `rax` |
| `MEMORY` | touched an address without memory, or wrote to a read-only piece | plays the device, or gives up |
| `MSR` | read or wrote a model-specific register | answers in `edx:eax`, or enters a #GP |
| `CPUID` | asked what the processor can do | answers |
| `HALT` | waits for an interrupt | sleeps until it has one |
| `HYPERCALL` | ran `vmmcall` (AMD) or `vmcall` (Intel) | whatever the two agreed on |
| `INSTRUCTION` | ran another one it may not | does it, or enters a #UD |
| `SHUTDOWN` | had a triple fault | resets or ends the guest |
| `INTERRUPTED` | did nothing: a signal, or `RAT_HVM_KICK` | looks why, runs on |
| `INVALID` | has registers the processor refuses | mends them |
| `NO_MEMORY` | touched a page, and there is none left | ends the guest, or waits |

`struct rat_hvm_run` keeps the general registers, `rip` and the flags from
one `RUN` to the next. To go on after the instruction the guest stopped
at, set `rip = next_rip`. For `MEMORY` the length is not known; the
instruction's bytes are given where the processor has them. The system
registers are in `struct rat_hvm_state` (`GET_STATE`, `SET_STATE`).

**Interrupts.** Set `run.irq = RAT_HVM_IRQ | vector`. The guest takes it
as soon as its interrupt flag and `cr8` allow, without another stop;
`run.irq` is 0 once it has. NMIs and exceptions go into `run.event`. To
interrupt a guest that is running, another thread kicks it, and the
processor's own thread sets `run.irq`. A kick is never lost: it counts for
the next `RUN` if none is running.

**Time.** The guest's time stamp counter is the computer's plus
`tsc_offset`. There is no timer: the program keeps one.

**What the guest does without the program:** its page tables, its control
and debug registers, FPU, SSE and AVX (with the parts LeptOS switched on),
and the MSRs for system calls, the FS and GS bases and the PAT. EFER stops
it: do the write in `rat_hvm_state.efer`.

### AMD and Intel

A program need not know which one it has; `rat_hvm_info.vendor` says so.
The guest sees these differences:

- The hypercall is another instruction; the wrong one is a #UD.
- Intel never gives the bytes of an instruction that touched a device.
- On Intel, setting CR0's CD and NW (caches off) has no effect: the guest
  reads back what it wrote, its memory stays cached.
- `rdtscp` and `invpcid` are a #UD on Intel. `hvm_cpuid` offers neither on
  any processor.

## The library

`<hvm.h>`, in the C library, is the way to use all this from C. It asks
`virtd`, sets errno, and helps with the usual: 64-bit mode at once,
`cpuid`, exceptions.

```c
uint64_t max;
if (hvm_create(&max) != 0 || hvm_cpu_add() != 0)
    ...                                     /* errno; hvm_info says why */
char *ram = hvm_memory(0, 64 << 20, 0);     /* put page tables and code in it */

struct rat_hvm_state s;
hvm_get_state(0, &s);
hvm_long_mode(&s, 0x1000);                  /* page tables at 0x1000 */
hvm_set_state(0, &s);

struct rat_hvm_run r = { .rip = 0x8000, .rflags = 2 };
while (hvm_run(0, &r) == 0) {
    switch (r.exit) {
    case RAT_HVM_EXIT_CPUID:       hvm_cpuid(&r, 0, 1); break;
    case RAT_HVM_EXIT_IO:          port(&r); r.rip = r.next_rip; break;
    case RAT_HVM_EXIT_INTERRUPTED: break;
    default:                       return r.exit;
    }
}
```

The DevKit's `examples/linuxguest` is a complete one: it plays a serial
port, an interrupt controller, a timer and a clock, and Linux boots on it
to a shell.

In the simulator `hvm_info` says that there is no such processor.

## How it is kept apart

- The guest sees only the memory it was given. Its addresses go through
  page tables of the kernel's that it cannot reach.
- Every port and every MSR but those above stops it, and so do the SVM
  and VMX instructions. It cannot turn interrupts off for LeptOS: a tick or a
  device always stops it, and the scheduler gives others their turn.
- The registers a program sets are not checked: the processor refuses
  what makes no sense, or the guest crashes, alone.
- #DB and #AC stop it too. A guest can make a processor raise them without
  end, with no interrupt getting in between.
- There is no protection against guests that measure what the processor
  guesses ahead (Spectre and its relatives, on Intel also L1TF), as there is none between
  programs. Do not run a guest you do not trust beside secrets.

## Testing

`vmtest` is one of the boot tests (GRUB: Tests > Boot tests). It runs
small guests in real and in 64-bit mode and checks each reason to stop,
interrupts, NMIs and exceptions, the clock, that the program's own
registers stay its own, four processors counting together, guests that
spin, step through themselves, have registers that make no sense, or are
killed. It checks the memory from the program's side, that all of it
comes back, and, with an account it makes and removes, who may have a
guest and the limits of the file (yours is put aside meanwhile).

QEMU offers SVM in its software mode with `-cpu max`, so no AMD processor
is needed for it. That is all it was tested on so far: no real AMD
processor yet. QEMU 4.2 differs from one in places (it runs one more
instruction before an interrupt, takes any register values, and does not
stop a guest at `xsetbv`).

VT-x was tested in Bochs, whose models of Intel's processors have it with
EPT (QEMU's software mode does not). No real Intel processor yet either.

## Files

| File | What |
|---|---|
| `src/kernel/hardware/virt.c`, `virt.h` | which of the two the processor has, switching it on for each processor; what both offer the system call |
| `src/kernel/hardware/svm.c`, `asm/svm.asm` | AMD's SVM: a guest's registers, running it until it stops |
| `src/kernel/hardware/vmx.c`, `asm/vmx.asm` | the same with Intel's VT-x |
| `src/kernel/process/hvm.c`, `hvm.h` | the system call: guests, their memory and processors, grants |
| `src/include/rat/hvm.h` | its records and numbers |
| `src/user/posix/hvm.c`, `include/hvm.h` | the library |
| `src/user/apps/virtd/`, `src/include/rat/virt.h` | the service that says who may have one |
| `src/drive/etc/virt.conf` | the limits |
| `src/user/apps/vmtest/` | the test |
