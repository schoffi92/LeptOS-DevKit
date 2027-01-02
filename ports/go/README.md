# Go for LeptOS

Go 1.27.5 with a new `GOOS=leptos` (amd64): a toolchain on Linux or WSL
that cross-compiles Go programs for LeptOS. It's not a pack: Go itself
stays on the build machine, and what it makes goes into packs
(`ports/micro` is the first).

```sh
./build.sh                    # fetch, patch, make.bash: upstream/bin/go
./leptos-go build -o hello .  # go with GOOS=leptos GOARCH=amd64
./build.sh clean
```

A program is an ELF executable for LeptOS with interpreter `/lib/ld.so`
that needs only `libc.so.2`: it's linked by Go's own linker, without cgo
or the devkit's compiler. `-ldflags="-s -w"` strips it.

## How it's made

Like Go on Solaris and AIX, the runtime and `syscall` call the C library
and never the kernel: each function is a `//go:cgo_import_dynamic` import
from `libc.so.2`, called on the system stack (`asmcgocall`). LeptOS's
libc gives the program its threads (pthreads, with `g` in TLS at
`-8(%fs)`), signals, memory, files and sockets.

- `leptos.patch` (to Go's own files): `leptos` in the lists of systems and
  build tags (`internal/syslist`, `zgoos_*.go`, `zosarch.go`, `cmd/dist`),
  the linker (`Hleptos`: ELF with `/lib/ld.so`, the `main` and
  `posix_stack_size` that LeptOS's `crt1` looks for), and the shared
  code taking `leptos` where it suits (poll, os, net, ...).
- `files/src/` (new files): `runtime/*_leptos*` (startup, threads,
  signals, memory, a poll(2) netpoller), `syscall/*_leptos*`,
  `internal/syscall/unix/*_leptos*`, `os/*_leptos*` and a few others.
- `mkdefs.sh GOROOT` makes `syscall`'s generated files again
  (`ztypes`, `zerrors`, `zsyscall`) from the devkit's headers, with
  `mkerrors.py` (macros from `gcc -E -dM`, values from cgo).

## How it differs

| Go wants | On LeptOS |
|---|---|
| every libc function it imports | `ld.so` refuses to load a program that imports a name `libc.so.2` doesn't have, so the port imports none of those: they're Go stubs (`ENOSYS`) or done another way |
| `mmap` to reserve address space without memory behind it | `mmap` maps real, zeroed pages, at most 256 MiB per call: reserving is bookkeeping in `mem_leptos.go`, in a region the runtime keeps for itself (64 TiB up), and pages are mapped when used. The runtime's heap arenas live there too |
| `madvise` to give memory back | none: freed pages stay with the program |
| `sigaltstack` | none: signals run on the thread's stack, which the runtime keeps 6 KiB larger (`stackSystem`) |
| `epoll`/`kqueue` | AIX's netpoller over `poll` (at most 64 descriptors per call, ~20 ms late on pipes and terminals) |
| `fchdir`, `fchmod`, `fchown` | none: `os` remembers the absolute name a file was opened by, and goes by that (`Chdir`, `Chmod`, `Chown` of an `*os.File`) |
| `openat` and the other `*at` calls | emulated for `AT_FDCWD` and absolute names only; `os.RemoveAll` and `os.Root` go by name (as on `js`) |
| `getdents` | `opendir`/`readdir` (`os.ReadDir`); `syscall.ReadDirent` gives `ENOSYS`. `d_type` has only `DT_DIR` and `DT_REG` |
| `socketpair`, `sendfile`, `getrlimit`, `chroot`, `setgroups` | `ENOSYS` (and `os/exec` doesn't need them) |
| `fork` + `execve` | `fork1` and `execve`, from the C library, as on Solaris; `Setsid`, `Setpgid`, `Setctty`, `Foreground` work |
| cgo | not built: `CGO_ENABLED=0` |

## Tests

On LeptOS 2027.1 itself one Go program has started: micro (`../micro`).
Go's own tests have not run there. `test/run_host_tests.sh` tries the
same `GOOS=leptos` code on
Linux or WSL: with the build tag `leptoshost` the runtime and `syscall`
take glibc's layouts (signal numbers, `sigaction`, `ucontext`, termios)
from the `*_leptoshost*` files, `test/hostlibc.c` makes a `libc.so.2` of
glibc that has what LeptOS's libc has and glibc lacks (`posix_start_dyn`,
`__errno`, `issetugid`), and the programs are linked with glibc's
`ld.so`.

- `test/checks/`: 16 checks: goroutines, channels, the GC (with 300 MiB
  at once), timers, preemption, nil and divide faults turned into panics,
  deep stacks, signals, files, `os/exec`, pipes, TCP, HTTP, threads,
  environment. All pass.
- `go test -short` of 33 packages, among them `runtime`, `os`, `syscall`,
  `net`, `net/http`, `crypto/tls`, `os/exec`, `os/signal` and `time`: all
  pass, but for the tests of what LeptOS lacks (`socketpair`, `getdents`,
  `getrlimit`, removal past `PATH_MAX` without `*at`, `os.Executable` once
  `argv[0]` is changed), which `run_host_tests.sh` skips.

The checks on Linux found bugs that LeptOS would have had as well: calls
into C on a stack not aligned to 16 bytes, a thread's start routine that
didn't keep the registers C expects kept (a crash when a thread locked to
a goroutine ended), a GC that could wait forever for the netpoller's lock
while a poll blocked, and heap arenas placed where the C library maps.
