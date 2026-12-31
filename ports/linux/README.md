# Linux

A small Linux in a terminal window, for LeptOS: Alpine Linux in a virtual
machine of its own (`<hvm.h>`, [docs/virtual-machines.md](../../docs/virtual-machines.md)).
What you install and change in it is kept.

```sh
linux                       # a shell; "exit" leaves
linux uname -a              # one command
cat list | linux sort -u    # its input, output and exit status are the command's
linux --stop                # end it, in all windows
linux --reset               # throw this Linux away and begin anew (asks first)
linux -m 2048               # its memory in MiB (1024 unless you say)
linux -v                    # show the kernel's messages as it starts
```

It needs a processor with AMD's SVM or Intel's VT-x, switched on in the
firmware's setup, and the right to virtual machines: an administrator gives
it with `sudo usermod -v NAME`, and it counts at once.

All windows and commands share one Linux, up to ten at a time; more wait. The
first one starts it in the background; 15 seconds after the last has ended it
stops, and with it whatever still runs in it. `-m` and `-v` count only for a
start. If it goes wrong, `~/.local/share/linux/log` has Linux's last words.

It has one processor and no graphics.

## Your LeptOS files

They are in `/mnt/leptos`: `/home/ann/notes` on LeptOS is
`/mnt/leptos/home/ann/notes` in Linux. Linux starts in the folder you are in
on LeptOS, so `linux grep -r word .` does what it says (from `/`, as on a
start from the desktop, it is root's home in Linux).

What Linux does there is done with your rights on LeptOS, no more: you are
root in Linux, but LeptOS's own files stay read-only for you, and those you
may not read cannot be read. **But all that you may change, Linux may change
too:** `rm -rf /mnt/leptos/home/ann` deletes your files. In lists, your own
files are root's and all others nobody's.

What is different there:

- What the file system on LeptOS cannot do, Linux cannot do there: RatFS has
  no hard links and shortens a file only to nothing. A path has at most 255
  bytes.
- Devices, pipes and sockets cannot be opened, nor files mapped for shared
  writing. SQLite in WAL mode, for one, needs that.
- File locks count among Linux programs, not between them and LeptOS's.
- A link to `/x` on LeptOS shows as one to `/mnt/leptos/x`.
- A file that Linux deletes while a program has it open is called
  `.linux-deleted-...` on LeptOS until that program closes it. After a crash
  such a file may be left; delete it.
- Work with many small files is faster in Linux's own folders, such as `/root`.

## The network

Programs in Linux reach what LeptOS reaches: `apk add git`, `git clone`,
`ssh`, `wget`. The program plays the router and makes the connections itself,
with ordinary sockets, so LeptOS's firewall sees them as the program's
(pack `linux`), and nobody can connect to Linux from outside.

- Servers on LeptOS itself are at `100.115.92.1` in Linux, also those that
  listen only on `127.0.0.1`.
- Up to 13 TCP connections at a time, fewer with more windows open, as LeptOS
  gives a program 32 descriptors. One more waits until another ends.
- IPv4 only; TCP, UDP and `ping`, no `traceroute`.

## Your Linux is one file

`~/.local/share/linux/disk`. The pack brings a small one, which is copied
there at the first start (14 MB). It grows as Linux writes, up to 32 GB, and
room that Linux gives back is used again, though the file does not shrink.
What Linux has flushed (`sync`) survives a crash or a power cut.
Copy the file while Linux is not running, and you have a backup.

Linux itself cannot open or delete that file.

## How it is made

| File | |
|---|---|
| `main.c` | the options, the disk's first copy |
| `machine.c` | the virtual machine and its processor |
| `boot.c` | puts the kernel into its memory |
| `pc.c` | the old PC's parts: interrupts, timer, clock, serial port |
| `virtio.c` | the PCI bus and what all virtio devices share |
| `disk.c` | the disk and its file (`disk.h` describes that) |
| `files.c` | LeptOS's files for Linux: a server for 9P2000.L |
| `net.c`, `netsys.c` | the network: the router, its TCP and UDP |
| `link.c` | the way to the agent; random numbers |
| `host.c` | the background program's side of the windows, and how they find it |
| `session.c` | your terminal's side of a command |
| `guest/init.c` | the agent: Linux's first program, starts what you ask for |
| `proto.h` | what those two say to each other |
| `kernel.config`, `mkguest.sh`, `mkdisk.py` | the kernel's options; the disk |

`./build.sh` makes `linux.lapp`, on Linux or in WSL. `SOURCES` says where the
sources of all that is in the pack are.

## Tests

`./build.sh tests`, then `test/run_host_tests.sh`. The disk file is tried
against a copy in memory, with power cuts (`test/disktest.c`), and the file
server and the network with millions of senseless messages
(`test/filestest.c`, in an empty folder that is its root; `test/netfuzz.c`,
in a network of its own), and the background program
with windows that come, flood and vanish (`test/hosttest.c`). `test/run_host_tests.sh internet` installs git from
Alpine's server, over the real network. The rest runs
the program with real guests, on Linux's KVM (`test/hvm_kvm.c` stands in for
`<hvm.h>`) in a QEMU that plays an AMD processor: `test/outer.sh`,
`test/parts.sh`.

On LeptOS itself it ran in emulators only, on no real computer yet:

- in QEMU 10 without KVM (`-cpu max`: AMD's SVM), the whole program: windows,
  commands, files, network, `apk add`. With several emulated processors that
  run side by side, QEMU now and then leaves the guest twice, and Linux stops
  with "nothing at address ...": give it `-accel tcg,thread=single`;
- in Bochs 3.0 as an Intel Core i7-1065G7 (VT-x) and as an AMD Ryzen 7 1700:
  the first start and single commands. Bochs leaves out the guest's CR2 with
  SVM, so programs in Linux crash there now and then; not with VT-x.

VirtualBox does not pass nested paging on to its guests on AMD: there `linux`
only says that it cannot run.
