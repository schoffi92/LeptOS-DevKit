# POSIX on LeptOS

What of POSIX a C program finds on LeptOS, and how that compares with
macOS, FreeBSD and Linux. This covers the C interface (POSIX.1, "System
Interfaces"), not the shell and utilities.

LeptOS's C library is newlib plus LeptOS's own POSIX layer, both in
`/lib/libc.so`; its headers are in the devkit (`include/`, and LeptOS's
own versions of the POSIX headers in `include/leptos/`). The LeptOS
column below was checked function by function against `libc.so` (LeptOS
2027.1, 2026-12-24): a function is counted as present only if libc.so
exports it and it does more than fail. The system's own `docs/posix.md`
has the same from the inside, with how each part is built.
The macOS, FreeBSD and Linux columns describe macOS 15, FreeBSD 14 and
Linux with glibc 2.39 (Ubuntu 24.04), from general knowledge.

In short: LeptOS has every interface of POSIX.1-1990 (`fork` with
copy-on-write, the `exec` family, `fcntl` record locks, FIFOs, real,
effective and saved IDs with set-user-ID programs, the `ustar` and
`cpio` formats; the boot test `p90test` checks them) and most of what a
portable program uses from the later editions (sockets, threads,
`posix_spawn`, `poll`, `dlopen`). Missing are the `*at` calls,
Unix-domain sockets, IPv6, shared memory, POSIX timers and message
queues. It is not certified, and does not say it conforms to a later
edition.

## Compared with macOS, FreeBSD and Linux

| | macOS | FreeBSD | Linux (glibc) | LeptOS |
|---|---|---|---|---|
| Conformance | Certified UNIX 03 (POSIX.1-2001 era) | Not certified; close to POSIX.1-2008 | Not certified (glibc aims at POSIX.1-2008/2017) | All of POSIX.1-1990 (`_POSIX_VERSION` 199009); parts of the later editions; not certified |
| C library | libSystem (FreeBSD-derived libc) | FreeBSD libc | glibc | newlib + LeptOS's POSIX layer |
| `fork`, `exec*` | Yes | Yes | Yes | Yes: `fork` copy-on-write, all six `exec`s (`ENOSYS` in the simulator). No `vfork`, `fexecve` |
| `posix_spawn` | Yes, a system call; `addchdir_np` | Yes (on `vfork`); `addchdir_np` | Yes (on `clone`); `addchdir_np` | Yes, the lighter way (and the simulator's only one): file actions, flags, process group, signal mask and defaults, `POSIX_SPAWN_SETSID`; no `addchdir` |
| Signals between processes | Yes | Yes | Yes | Yes: `kill`, `killpg`, `SIGCHLD`, `EINTR` and `SA_RESTART` |
| `SA_SIGINFO`, `siginfo_t` | Yes | Yes | Yes | Yes (sender, child status, fault address) |
| Realtime signals, `sigqueue` | No | Yes | Yes | No (signals 1-31; no `sigqueue`) |
| `sigwaitinfo`, `sigtimedwait` | No | Yes | Yes | Yes |
| `sigaltstack` | Yes | Yes | Yes | Yes |
| Sessions and job control | Yes | Yes | Yes | Yes: `setsid`, `setpgid`, `tcsetpgrp`, `SIGTSTP`/`SIGTTOU` from the terminal |
| Real, effective, saved IDs; set-user-ID programs | Yes | Yes | Yes | Yes (`seteuid`, `setegid`; set-ID files on the root volume only); no supplementary groups |
| Threads (pthreads) | Yes | Yes | Yes | Yes, at most 63 per process, on all cores (32 at most) |
| Thread cancellation | Yes | Yes | Yes | No (`pthread_cancel` fails) |
| Barriers, spin locks, `pthread_mutex_timedlock` | No | Yes | Yes | Yes |
| Robust and priority-inheritance mutexes | No | Yes | Yes | No |
| Unnamed semaphores (`sem_init`) | No (`ENOSYS`) | Yes | Yes | Yes |
| Named semaphores (`sem_open`) | Yes | Yes | Yes | No (fail with `ENOSYS`) |
| `clock_gettime` | Yes | Yes | Yes | Yes |
| `clock_nanosleep`, `clock_getres` | No / Yes | Yes | Yes | No |
| POSIX timers (`timer_create`) | No | Yes | Yes | No: `alarm` and `setitimer` |
| Asynchronous I/O (`aio_*`) | Yes | Yes | Yes (threads in glibc) | No |
| Message queues (`mq_*`) | No | Yes | Yes | No |
| `shm_open`, `mmap` of files | Yes | Yes | Yes | `mmap` of a file as a copy: `MAP_PRIVATE` and read-only `MAP_SHARED`; no writable `MAP_SHARED`, no `shm_open` |
| System V IPC | Yes | Yes | Yes | No |
| `*at` calls (`openat`, ...) | Yes | Yes | Yes | No |
| `mkfifo` | Yes | Yes | Yes | Yes (RatFS and ext2) |
| File locks | Yes | Yes | Yes | `fcntl` record locks (`F_SETLK`, `F_SETLKW` with deadlock detection); no `flock`, `lockf` |
| Unix-domain sockets, `socketpair` | Yes | Yes | Yes | No (`socketpair` fails) |
| IPv4 / IPv6 | Both | Both | Both | IPv4 only: TCP and UDP, broadcast; `getifaddrs`, `if_nametoindex`; no multicast |
| Waiting for many descriptors | `poll`, `select`, kqueue | `poll`, `select`, kqueue | `poll`, `select`, epoll | `poll` (64 at most) and `select`; nothing like kqueue or epoll |
| Pseudo-terminals | `posix_openpt` | `posix_openpt` | `posix_openpt` | `openpty` only (the ends have no names) |
| Resource limits (`getrlimit`) | Yes | Yes | Yes | No |
| `dlopen` | Yes | Yes | Yes | Yes (`dlclose` keeps the library; no `dladdr`) |
| Locales | Full | Full | Full | newlib's: C and UTF-8 |
| Open files per process | thousands | thousands | 1024 by default (raise with `ulimit`) | 32 |

## LeptOS, area by area

### Processes

- **Works:** `fork` (copy-on-write; only the calling thread goes on;
  open file descriptions shared with the child), `execve`, `execv`,
  `execvp`, `execl`, `execle`, `execlp` (`#!` scripts; the `p` forms
  search `PATH`, then a pack's command of that name),
  `posix_spawn`, `posix_spawnp` (looks in `$PATH`, then
  `/bin/<name>`, then `/apps/<name>/bin/<name>`), `waitpid`, `wait`,
  `_exit`, `atexit`, `getpid`, `getppid`, `getpgrp`, `getpgid`,
  `setpgid`, `setsid`, `getsid`, `system` and `popen` (`/bin/sh -c`,
  started with `posix_spawn`).
- **Spawn attributes** (refused with `ENOSYS` in the simulator):
  `setflags`, `setpgroup`, `setsigmask`, `setsigdefault`, and the flags
  `POSIX_SPAWN_SETPGROUP`,
  `POSIX_SPAWN_SETSIGMASK`, `POSIX_SPAWN_SETSIGDEF`,
  `POSIX_SPAWN_SETSID`. LeptOS's own: `posix_spawnattr_setuser_np`
  (the child acts for another user; root only) and glibc's
  `posix_spawn_file_actions_addtcsetpgrp_np`. No scheduling attributes.
- **File actions:** `addopen`, `adddup2`, `addclose`; no `addchdir`
  (change the directory around the spawn, or have the child do it).
- **In the simulator** (its processes are the host's): `fork` and the
  `exec` family fail with `ENOSYS`.
- **Not inherited by a `fork`ed child:** sockets and directory streams.
  Sockets do not survive `exec` either.
- **Missing:** `vfork`, `fexecve`, `waitid`.

`waitpid` reports how a child ended as on Linux (`WIFEXITED`,
`WIFSIGNALED`, `WIFSTOPPED`, `WIFCONTINUED`). `WCOREDUMP` is always 0.

### Signals

Signals are the kernel's: a signal from another process, the terminal or
a fault reaches a handler, interrupts a waiting call (`EINTR`, or a retry
with `SA_RESTART`), and waits while it is blocked. The numbers are
newlib's (1 to 31); see `include/rat/signal.h`.

- **Works:** `kill` (another process, a process group with a negative
  pid, 0 to test), `killpg`, `raise`, `signal`, `sigaction` (with
  `SA_SIGINFO`, `SA_RESTART`, `SA_NODEFER`, `SA_RESETHAND`,
  `SA_NOCLDSTOP`, `SA_NOCLDWAIT`), `sigprocmask`, `pthread_sigmask`,
  `pthread_kill`, `sigpending`, `sigsuspend`, `sigwait`, `sigwaitinfo`,
  `sigtimedwait`, `siginterrupt`, `alarm`, `pause`, `setitimer`,
  `getitimer`, `psignal`, `psiginfo`, `strsignal`, `abort`, and the
  `sigemptyset` family.
- **Missing:** `sigqueue`, realtime signals, the System V
  calls (`sighold`, `sigrelse`, `sigignore`, `sigset`).
- **A handler's third argument** is a `ucontext_t` (`<ucontext.h>`): the
  registers, by Linux's `REG_*` names, which the handler may change. No
  `getcontext` or `makecontext`.
- `sigsetjmp` and `siglongjmp` are newlib's macros. `sigsetjmp` with a
  saved mask uses `sigprocmask`, which is there.

### Users and groups

- **Works:** real, effective and saved IDs: `getuid`, `geteuid`,
  `getgid`, `getegid`, `setuid`, `setgid`, `seteuid`, `setegid`;
  set-user-ID and set-group-ID programs (on the root volume only);
  `issetugid`; `getgroups` (it returns no groups); `getlogin`, `cuserid`
  (declared for `_GNU_SOURCE`), `getpwnam`, `getpwuid` and their `_r`
  forms, `getgrnam`, `getgrgid`.
- **Missing:** `setreuid`, `setregid`, supplementary groups
  (`setgroups`, `initgroups`), `getlogin_r`, `getgrnam_r`, `getgrgid_r`,
  and walking the databases (`getpwent`, `getgrent` and their set/end
  calls).

### Files and directories

- **Works:** `open`, `close`, `read`, `write`, `pread`, `pwrite`, `readv`,
  `writev`, `lseek`, `dup`, `dup2`, `pipe`, `fcntl` (with record locks),
  `ioctl`, `fsync`,
  `fdatasync` (the same as `fsync`), `ftruncate`, `truncate`, `stat`,
  `fstat`, `lstat`, `access`, `chmod`, `chown`, `lchown`, `link`,
  `symlink`, `readlink`, `unlink`, `rename`, `mkdir`, `rmdir`, `umask`,
  `creat`, `mkfifo`, `pathconf`, `fpathconf`,
  `utime`, `utimes`, `utimensat`, `futimens`, `realpath`, `chdir`,
  `getcwd`, `statvfs`, `fstatvfs`; `opendir`, `readdir`, `closedir`,
  `rewinddir`, `scandir`, `alphasort`, `glob`, `fnmatch`; `mkstemp`,
  `mkdtemp`, `mkostemp`, `tmpfile`.
- **Missing:** the `*at` calls (`openat`, `fstatat`, `unlinkat`,
  `mkdirat`, `renameat`, `fchmodat`, `faccessat`, `linkat`, `symlinkat`,
  `readlinkat`, `fchownat`, `mkfifoat`, `mknodat`), `fdopendir`, `dirfd`,
  `fchdir`, `fchmod`, `fchown`, `mknod`, `dup3`,
  `pipe2`, `flock`, `lockf`, `posix_fadvise`,
  `posix_fallocate`, `readdir_r`, `seekdir`, `telldir`, `nftw`, `ftw`,
  `wordexp`.
- A process has at most **32 descriptors**. Names are up to 255 bytes
  (123 characters on RatFS, the system's filesystem). RatFS has no hard
  links (`EPERM`); ext2 has.

### Terminals

- **Works:** `isatty`, `ttyname`, `ctermid`, `tcgetattr`, `tcsetattr`,
  `cfmakeraw`, the line speeds (`cfgetispeed`, `cfsetispeed`,
  `cfgetospeed`, `cfsetospeed`: kept, meaningless on a pseudo-terminal),
  `tcdrain`, `tcflush`, `tcflow`, `tcsendbreak`,
  `tcgetpgrp`, `tcsetpgrp`, `tcgetsid`, `tcgetwinsize`, `tcsetwinsize`,
  `openpty` (`include/leptos/pty.h`), and the `ioctl`s `TIOCGWINSZ`,
  `TIOCSWINSZ`, `TIOCSCTTY`, `TIOCNOTTY`, `TIOCGPGRP`, `TIOCSPGRP`,
  `TIOCGSID`, `FIONREAD`, `FIONBIO`. With `ISIG`, Ctrl-C, Ctrl-\ and
  Ctrl-Z send `SIGINT`, `SIGQUIT` and `SIGTSTP` to the foreground group.
- **Missing:** `ttyname_r`, `posix_openpt`,
  `grantpt`, `unlockpt`, `ptsname`, `forkpty`, `login_tty`.

### Waiting on descriptors

`poll` and `select` work; `poll` takes at most 64 descriptors. Sockets
wait in the network server; pipes and terminals are looked at about every
20 ms, so they are seen up to 20 ms late. `pselect` and `ppoll` are
missing (block the signals around the call instead).

### Memory

- **Works:** `mmap` of anonymous memory, and of a file as a copy of it
  (`MAP_PRIVATE`, or `MAP_SHARED` read-only), `munmap`, `mprotect`,
  `aligned_alloc`, `sbrk`.
- **W^X:** `mmap` and `mprotect` never give memory that is writable and
  executable at once (`EACCES`). A JIT must write the code, then switch
  the pages to `PROT_READ | PROT_EXEC`, or map them twice with
  `jit_map_np` (LeptOS's, `<sys/mman.h>`).
- **Reserved addresses:** `mmap` with `PROT_NONE`, `MAP_NORESERVE` or
  `MAP_FIXED`, or of more than 256 MiB, takes no memory until a page is
  used. `mprotect` opens and closes parts; `madvise(MADV_DONTNEED)` gives
  their memory back. Not in the simulator.
- **Missing:** a writable `MAP_SHARED` of a file (`ENODEV`), `msync`,
  `mlock` and the rest of that
  family, `mremap`, `shm_open`, `shm_unlink`,
  `posix_memalign` (use `aligned_alloc`), `brk`.
- **Stacks:** a program starts on a 16 KiB stack unless it defines
  `const size_t posix_stack_size = ...;` (`docs/c-apps.md`).

### Time

- **Works:** `time`, `clock_gettime`, `clock_settime`, `gettimeofday`,
  `nanosleep`, `sleep`, `times`, `getrusage` (times only), `alarm`,
  `setitimer`, `strftime`, `strptime`, `tzset`, `localtime_r`,
  `gmtime_r`, `sysconf`, `uname`, `gethostname`.
- **Missing:** `clock_getres`, `clock_nanosleep`, POSIX timers
  (`timer_create` and the rest), `getrlimit`, `setrlimit`,
  `getpriority`, `setpriority`, `nice`, `ulimit`, `confstr`,
  `sethostname` (`sudo hostname NAME` sets the name).

### Sockets

- **Works:** `socket`, `bind`, `listen`, `accept`, `accept4`, `connect`,
  `send`, `recv`, `sendto`, `recvfrom`, `sendmsg`, `recvmsg`,
  `shutdown`, `getsockopt`, `setsockopt`, `getsockname`, `getpeername`,
  `getaddrinfo`, `getnameinfo`, `gethostbyname`, `inet_pton`,
  `inet_ntop`. IPv4 TCP and UDP only.
- **Fails:** `socketpair` (`EOPNOTSUPP`).
- **Interfaces:** `getifaddrs`, `if_nametoindex`, `if_indextoname`,
  `if_nameindex`.
- **Missing:** `AF_UNIX`, `AF_INET6`, passing descriptors
  (`SCM_RIGHTS`).
- Sockets are not passed on to programs started with `posix_spawn`.

### Threads

- **Works:** creating, joining and detaching threads, `pthread_once`,
  keys, mutexes (normal, recursive, error-checking, `timedlock`),
  condition variables (with `pthread_condattr_setclock`), read-write
  locks, spin locks, barriers, `pthread_kill`, `pthread_sigmask`,
  `pthread_attr_setstacksize`, `pthread_setname_np`, `sched_yield`.
  `docs/threads.md` has the details.
- **Several processors:** threads run at once on every core. With
  `_GNU_SOURCE`: `sched_setaffinity`, `sched_getaffinity`,
  `pthread_setaffinity_np`, `pthread_getaffinity_np`, `sched_getcpu` and
  the `CPU_*` macros, as on Linux (32 cores at most). `docs/smp.md` in
  the LeptOS sources has the details.
- **Limits:** at most 63 threads besides the main one. A new thread's
  stack is 256 KiB, with a guard page, unless its attributes say otherwise
  (16 KiB at least).
- **`pthread_atfork`:** its handlers run around `fork`, in POSIX's order.
- **Do nothing:** `pthread_setschedparam`, `pthread_testcancel`. There is one
  scheduling policy (`SCHED_OTHER`) and one priority: `sched_setscheduler`
  and `sched_setparam` accept only those.
- **Fails:** `pthread_cancel` (`ENOSYS`).
- **Missing:** `pthread_attr_setstack`, priority-inheritance and robust
  mutexes (`pthread_mutexattr_setprotocol`, `setrobust`,
  `pthread_mutex_consistent`), `pthread_getcpuclockid`.

### Semaphores and IPC

- **Works:** unnamed semaphores (`sem_init`, `sem_wait`, `sem_trywait`,
  `sem_timedwait`, `sem_post`, `sem_getvalue`, `sem_destroy`), within
  one process.
- **Fail with `ENOSYS`:** `sem_open`, `sem_close`, `sem_unlink`.
- **Missing:** message queues (`mq_*`), System V IPC (`msgget`,
  `semget`, `shmget`, `ftok`), asynchronous I/O (`aio_*`,
  `lio_listio`).

LeptOS programs talk to each other through pipes, sockets on 127.0.0.1,
and LeptOS's own messages (`include/rat/abi.h`).

### Shared libraries

`dlopen`, `dlsym` and `dlerror` work (`docs/shared_libraries.md`).
`dlclose` returns 0 and keeps the library loaded. `dladdr` and
`dl_iterate_phdr` are missing.

### The rest of the C library

newlib gives the ISO C library and much of POSIX's: `getopt`,
`getopt_long`, `setenv`, `unsetenv`, `putenv`, `regcomp`, `iconv`,
`setlocale`, `newlocale`, `uselocale`, `nl_langinfo`, `open_memstream`,
`fmemopen`, `getc_unlocked`, `random`, `getentropy`, `getrandom`,
`arc4random`, `strlcpy`, `qsort_r`, `hsearch`, `tsearch`.

- **`getline` and `getdelim`** are newlib's `__getline` and
  `__getdelim`: `#define getline __getline` (and the same for
  `getdelim`) before using them.
- **Missing:** `flockfile`, `funlockfile`, `ftrylockfile`, `syslog`,
  `crypt`, `catopen`, `clearenv`.

## Porting from Linux or the BSDs

| A program uses | On LeptOS |
|---|---|
| `fork` then `exec` | works as it is; `posix_spawn` is lighter, and the simulator has only that |
| `socketpair`, Unix-domain sockets | two `pipe`s, or TCP on 127.0.0.1 |
| `epoll`, `kqueue` | `poll` (at most 64 descriptors) |
| `timer_create` | `setitimer` (one timer per process), or a thread that sleeps |
| `shm_open`, a writable shared `mmap` of a file | threads in one process; write the file back yourself |
| `openat` and the other `*at` calls | the plain call with a path joined from the directory's |
| `getrlimit` | nothing to ask: 32 descriptors, the stack size you chose |
| `getline` | `#define getline __getline` |
| `posix_memalign` | `aligned_alloc` |
| `__linux__` checks | the devkit's compilers define `__linux__` and `__LeptOS__`: test `__LeptOS__` first |

The ports in the LeptOS DevKit repository's `ports/` (libuv, quickjs-ng,
V8, libc++) show these in practice: each has a `leptos.patch` and a README
listing what it changes.
