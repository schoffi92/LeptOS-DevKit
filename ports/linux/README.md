# Linux

A small Linux in a terminal window, for LeptOS: Alpine Linux in a virtual
machine of its own (`<hvm.h>`, [docs/virtual-machines.md](../../docs/virtual-machines.md)).
What you install and change in it is kept.

```sh
linux                       # a shell; "exit" leaves
linux uname -a              # one command
cat list | linux sort -u    # its input, output and exit status are the command's
linux --reset               # throw this Linux away and begin anew (asks first)
linux -m 2048               # its memory in MiB (1024 unless you say)
linux -v                    # show the kernel's messages as it starts
```

It needs an AMD processor with SVM, and the right to virtual machines: an
administrator gives it with `sudo usermod -v NAME`.

**Not there yet:** the network (so `apk add` cannot fetch anything), your
LeptOS files inside Linux, and more than one window at a time. It has one
processor and no graphics.

## Your Linux is one file

`~/.local/share/linux/disk`. The pack brings a small one, which is copied
there at the first start (14 MB). It grows as Linux writes, up to 32 GB, and
room that Linux gives back is used again, though the file does not shrink.
What Linux has flushed (`sync`) survives a crash or a power cut.
Copy the file while Linux is not running, and you have a backup.

You are root in this Linux, and that is root of the virtual machine only: on
LeptOS the program has your rights and no others.

## How it is made

| File | |
|---|---|
| `main.c` | the options, the disk's first copy |
| `machine.c` | the virtual machine and its processor |
| `boot.c` | puts the kernel into its memory |
| `pc.c` | the old PC's parts: interrupts, timer, clock, serial port |
| `virtio.c` | the PCI bus and what all virtio devices share |
| `disk.c` | the disk and its file (`disk.h` describes that) |
| `link.c` | the way to the agent; random numbers |
| `session.c` | your terminal's side of a command |
| `guest/init.c` | the agent: Linux's first program, starts what you ask for |
| `proto.h` | what those two say to each other |
| `kernel.config`, `mkguest.sh`, `mkdisk.py` | the kernel's options; the disk |

`./build.sh` makes `linux.lapp`, on Linux or in WSL. `SOURCES` says where the
sources of all that is in the pack are.

## Tests

`./build.sh tests`, then `test/run_host_tests.sh`. The disk file is tried
against a copy in memory, with power cuts (`test/disktest.c`). The rest runs
the program with real guests, on Linux's KVM (`test/hvm_kvm.c` stands in for
`<hvm.h>`) in a QEMU that plays an AMD processor: `test/outer.sh`,
`test/parts.sh`. **On LeptOS itself it has not run yet.**
