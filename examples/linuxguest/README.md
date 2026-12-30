# linuxguest

Boots Linux in a virtual machine on LeptOS, with the terminal as its serial
console: a small, complete example of `<hvm.h>`
([docs/virtual-machines.md](../../docs/virtual-machines.md)). One processor,
no disk, no network.

## What it needs

- A processor with AMD SVM or Intel VT-x and nested paging, switched on in
  the firmware's setup (`cat /proc/cpuinfo` on LeptOS says so). VT-x needs
  a LeptOS from 2026-12-31 or later.
- A user in the group `virt`: `sudo usermod -v NAME`, then log in again.
- A 64-bit Linux kernel: a distribution's `vmlinuz` (bzImage) or an ELF
  `vmlinux`, with the serial console built in, as most have it.

## Building and running

On the PC:

    make                    # linuxguest
    make initrd             # initrd.gz, from this machine's static busybox
                            # (Debian, Ubuntu: apt install busybox-static)

On LeptOS: `devkit install linuxguest`, or `make DEVKIT= lapp` in this folder.
The program is then `/apps/linuxguest/bin/linuxguest`.

Copy `linuxguest`, `initrd.gz` and the kernel to LeptOS, then:

    ./linuxguest -i initrd.gz vmlinuz

`-m MiB` sets its memory (256; `/etc/virt.conf` sets the limit), `-a "..."`
adds kernel options. `exit` in its shell ends it, and so does Ctrl+A x.

## The parts

| File | What |
|---|---|
| `main.c` | the loop around `hvm_run`, MSRs, the keyboard's thread and the timer's |
| `boot.c` | loads the kernel as Linux's 64-bit boot protocol says |
| `devices.c` | two 8259s, an 8254, a 16550 and the clock |
| `mkinitrd.sh` | makes the guest's first file system |

An interrupt is offered with `run.irq` each time the guest is entered, and
the 8259 hears that it was taken only once `run.irq` is 0. So the guest can
still mask it while it waits, as on a PC.

Tried with Linux 5.4 (Ubuntu's) and 5.10, on LeptOS in QEMU 4.2's software
emulation of SVM, and with 6.12 (Debian's) in Bochs' of VT-x and SVM. Not
yet on a real processor.
