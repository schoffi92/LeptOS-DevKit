# Threads

A LeptOS process can run several threads: kernel tasks that share its
address space, its handles and its pid, and are scheduled one by one like
any other task. POSIX programs use them through `<pthread.h>` and
`<semaphore.h>` in `libc.so`; native programs can use the system calls
directly.

Status: **complete**, in four steps:

| Step | What | Commit |
|---|---|---|
| C1 | kernel threads, futexes, FS base | 949aa35 |
| C2 | thread-local storage (`PT_TLS`) in the kernel and `ld.so` | 6096956 |
| C3 | newlib for threads: per-thread state, locks, a thread-safe POSIX layer | dc3333a |
| C4 | pthreads and semaphores in `libc.so` | this document's commit |

When this was written there was one processor, and threads took turns.
Now threads run at the same moment, each on its own core (`docs/smp.md`).
Locks were needed even before: a thread can be switched out at any
instruction (the timer), in the middle of an update another thread is
about to read.

---

## 1. The kernel

### Tasks and processes

A process (`struct process`, `src/kernel/process/process.h`) owns the
address space, the handles, the credentials and the pid. A task
(`struct task`, `sched.h`) is something the scheduler runs: registers,
a kernel stack, a state. Before threads every process had exactly one
task; now it has a list (`threads`, linked by `next_in_process`), at most
`PROCESS_MAX_THREADS` (64).

Each task has its own:

- **thread id** (`tid`). The main thread's tid is the pid; the others come
  from the same counter as pids, so a tid never names some other process.
- **FS base** (`fs_base`), written to `MSR_FS_BASE` at every switch. It
  points at the thread's thread-local storage (section 2).
- **call state** (`struct ipc_call call`): a thread blocked in `sys_call`
  waits for its own reply.
- **wait-queue link** (`wq`, `wq_next`, `wq_key`), for whatever it sleeps
  on: a futex, a server's queue of waiting acceptors, a mailbox.

Switching between two threads of one process does not reload CR3: the
address space is the same.

### Floating point, SSE and AVX

The x87, SSE and AVX registers belong to the thread: each task has its own
save area (`fpu_state`, `src/kernel/hardware/fpu.c`), saved when the task
stops running and loaded when it runs again, at every switch. (Saving
lazily, on the first use after a switch, would save little: compilers use
SSE for `memcpy` and every `double`, so nearly every thread would fault
for its registers anyway.)

- Where the CPU has XSAVE and AVX, the kernel turns on x87, SSE and AVX in
  XCR0 and saves with `xsave`. The area is 832 bytes on today's CPUs. CPUID
  leaf 0xD gives the size, and the area is 64-byte aligned, as `xsave`
  needs.
- Otherwise it uses `fxsave` (x87 and SSE, 512 bytes). Programs then see no
  AVX: FFmpeg, dav1d and SDL check CPUID's OSXSAVE bit and XCR0 before
  using it, as on any system.
- AVX-512 is left off: 2 KiB more for every thread, and code that often
  runs at a lower clock.
- A new thread starts from a clean template: everything zero, MXCSR
  `0x1F80` (exceptions masked, round to nearest).
- The kernel never touches these registers (it is compiled with
  `-mgeneral-regs-only`), so interrupts and system calls do not save them.

The boot log says which it is: `FPU: xsave, 832 bytes: x87 SSE AVX, saved
per task on every switch`. `avxtest` (in the tests pack) checks that the
kernel saves AVX, and that two threads keep their own `xmm`/`ymm`
registers across switches.

### System calls

| Call | Number | Does |
|---|---|---|
| `thread_create(entry, stack_top, arg, tls)` | 35 | a new thread running `entry(arg)` on the stack the caller mapped, FS base `tls` → tid |
| `thread_exit(code, done)` | 36 | the calling thread ends; if `done` is not 0 the kernel then sets that `uint32_t` to 1 and wakes its futex sleepers, once the thread is off its user stack (so a joiner may free it) |
| `futex_wait(&word, expected, timeout_ms)` | 37 | sleep while `*word == expected` (checked with interrupts off, so a change in between is never missed) → 0, `RAT_EAGAIN`, `RAT_ETIMEOUT` |
| `futex_wake(&word, n)` | 38 | wake up to `n` sleepers on `word` → how many |
| `set_fs_base(address)` | 39 | this thread's FS base |
| `gettid()` | 40 | this thread's id |
| `sleep(0)` | 3 | yield: let other ready threads run first (`sched_yield`) |

Futexes are keyed by (process, address), in 64 hash buckets
(`futex.c`); they work between threads of one process only.

### Ending

- A thread that returns from its entry function must call `thread_exit`
  (the user-space start code does).
- The last thread to end ends the process, with its exit code.
- `exit()` from any thread, or a `kill`, ends every thread
  (`end_threads`), and the process is freed when the last of them has been
  reaped (`process_thread_reaped`, `free_space`).
- A fault in any thread ends the whole process, as on other systems.

### IPC and threads

Calls are per thread: two threads can each be in `sys_call` to the same
server and each gets its own reply. Messages (`sys_send`/`sys_receive`)
are per process: any thread waiting in `receive` may take one.

A server answers with `reply(id)`. If `id` is the pid that `accept`
returned, the kernel picks **the call from that process accepted last**.
That is always right for a server that replies before it accepts the next
call, which most do. A server that defers replies (it accepts several
calls and answers them later, as `ptyd`, `netd`, `audiod`, `lockd` and
`xhcid` do) could answer the wrong call that way if two threads of one
client both wait in it at once. So it accepts with `RAT_ACCEPT_TID`, which
also gives the calling thread's tid, and replies to
`RAT_REPLY_TO_THREAD | tid`: exactly that call (`rat/abi.h`). Several
threads of a program may wait in one such service at the same time.

---

## 2. Thread-local storage

`__thread` variables (`_Thread_local`) work in programs and in shared
libraries. The layout is the x86-64 one ("variant II"):

```
   lower addresses                                              FS base (tp)
   ... | spare room (dlopen) | library N | ... | library 1 | program | TCB ...
                                                                    ^
                                                               tp[0] = tp
```

- The **thread control block** (TCB) is at the thread pointer, and its
  first word points to itself (`mov %fs:0` gives the thread pointer; the
  locks use it to tell threads apart).
- Each module's block sits below the TCB, at an offset fixed when the
  program starts.
- A **static** program's block is set up by the kernel from its `PT_TLS`
  segment (`setup_tls` in `process.c`).
- A **dynamic** program's blocks are laid out by `ld.so` for the program
  and every library it needs (`tls_layout`), and it handles the `TPOFF64`,
  `DTPMOD64` and `DTPOFF64` relocations and `__tls_get_addr`.
- A new thread gets fresh blocks from `ld.so` through the API it gives the
  program (`lib/ldso_api.h`, version 2: `tls_new`, `tls_free`).

**`dlopen` of a library with thread-locals works**, as with glibc:

- Every thread's block has **2 KiB of spare room** (`TLS_SURPLUS` in
  `ldso.c`) below the blocks of the objects loaded at the start.
- A `dlopen`ed library's block is placed in that room, at a fixed
  distance from the thread pointer like the others. Its code needs
  nothing different: `__tls_get_addr` and the `TPOFF64` relocation work
  as for any library.
- `ld.so` keeps a list of the live blocks (`tls_new` adds one, `tls_free`
  removes it). Before the library's constructors run, its initial values
  are copied into every thread's block, those of threads already running
  included. Threads made later get them from `tls_new`.
- A library whose thread-locals do not fit in the room left, or need an
  alignment above 16 bytes (the thread pointer's), cannot be `dlopen`ed.
  It can still be needed from the start (a `DT_NEEDED` entry), where
  there is no limit. Lua C modules (`lua_api.md`) are `dlopen`ed, so
  theirs share the 2 KiB.

`libc.so` and `libGL.so` (its current context) have thread-locals; SDL
`dlopen`s `libGL.so.1` when a program first asks for OpenGL.

---

## 3. The C library

### newlib

`tools/build-newlib.sh` builds newlib with:

- **`__DYNAMIC_REENT__`.** newlib keeps per-thread state in a
  `struct _reent`: `errno`, `strtok`'s place, `rand`'s seed, the buffers of
  `asctime` and the number conversions. It finds the current one through
  `__getreent()`. The main thread uses newlib's own (`_impure_ptr`); every
  other thread has one in its record (`posix/thread.c`). The setting also
  goes into the installed `newlib.h`, so every program compiled against it
  agrees.
- **Retargetable locking.** malloc, every `FILE`, the atexit list and the
  environment lock through `__retarget_lock_*` functions, which
  `posix/lock.c` provides. They are recursive futex locks that know their
  owner by its thread pointer. All ten functions and all eight static lock
  objects must be ours: newlib's no-op versions are one archive member,
  which `tools/shlib-archives.sh` drops from `libc.so` as soon as we define
  any of them.

`stdin`, `stdout` and `stderr` are the same streams in every thread
(newlib 4.6 always does this), and signal actions are the process's.
Each thread has its own blocked set (`pthread_sigmask`; a new thread
starts with its creator's), `pthread_kill` sends to one thread, `raise`
to the calling one, and `sigwait` lets one thread take signals that every
thread blocks (`docs/signals.md`, "Threads").

When `tools/build-newlib.sh` changes, `make` builds newlib again and
deletes what was compiled with the old one. The user programs' dependency
lists (`-MD`) name the headers found through `-isystem` too (newlib's, and
`src/user/posix/include`'s), so a change in one recompiles what uses it.

### The POSIX layer and the clients

- The filesystem, pty and socket clients (`lib/fs.c`,
  `lib/pty_client.c`, `posix/socket.c`) keep their request and reply
  buffers per thread in `libc.so` (`RAT_PER_THREAD` in `rat.h`). That
  macro is thread-local only where `RAT_SHARED_LIB` is defined (the
  `apppic` objects of the shared libraries): `ld.so` and the native
  programs build the same files and must have no thread-local storage.
- The mount table in `lib/fs.c` has a lock (`mount_lock`).
- The descriptor table (`fd_lock`) and `sbrk` (`heap_lock`) in
  `posix/syscalls.c` have locks. Reading and writing a descriptor take
  none: closing one that another thread is still using is the program's
  mistake, as in POSIX.
- `dlopen`, `dlsym`, and the loader's `tls_new`/`tls_free` run under
  `dl_lock`. `dlerror`'s message is per thread.

---

## 4. pthreads

`<pthread.h>`, `<semaphore.h>` and `<sched.h>` are LeptOS's own
(`src/user/posix/include`), and so is `<sys/_pthreadtypes.h>`. newlib's
makes every object a 32-bit number to be looked up somewhere; ours keep
their state in the object, so the static initialisers need no setup.

| Area | Functions | Notes |
|---|---|---|
| Threads | `pthread_create`, `join`, `detach`, `exit`, `self`, `equal`, `once`, `setname_np`/`getname_np` | default stack 256 KiB with a read-only guard page below it; detached threads are freed by the next `create` or `join` |
| Attributes | `pthread_attr_*`: detach state, stack size (≥ 16 KiB), guard size, scope, inherit, policy, priority | only `PTHREAD_SCOPE_SYSTEM` and `SCHED_OTHER` |
| Mutexes | `pthread_mutex_*` incl. `timedlock`, `pthread_mutexattr_*` | normal, recursive, error-checking |
| Condition variables | `pthread_cond_*` incl. `timedwait`, `pthread_condattr_setclock` | `CLOCK_REALTIME` (default) or `CLOCK_MONOTONIC` |
| Read-write locks | `pthread_rwlock_*` incl. try and timed forms | writers go first |
| Spin locks | `pthread_spin_*` | yield while taken (the holder may be waiting for its turn) |
| Barriers | `pthread_barrier_*` | |
| Thread-specific data | `pthread_key_create`/`delete`, `get`/`setspecific` | 64 keys, destructors at thread end (4 rounds) |
| Cleanup | `pthread_cleanup_push`/`pop` | run by `pop(1)` and `pthread_exit` |
| Semaphores | `sem_init`, `destroy`, `wait`, `trywait`, `timedwait`, `post`, `getvalue` | private only |
| Scheduling | `sched_yield`, `sched_get_priority_min`/`max` (0), `pthread_get`/`setschedparam` | one policy and one priority; setting one is accepted and ignored |

`pthread_exit` in the main thread waits for the other threads to end, then
ends the process through `exit(0)` (atexit handlers run, stdio is flushed).

How the waiting objects work (`posix/pthread_sync.c`): each sleeps on a
futex word in the object itself. Taking a free mutex, or posting a
semaphore nobody waits on, makes no system call. A condition variable is a
sequence number: a waiter notes it, gives up the mutex, and sleeps while
it is unchanged, so a signal in between is not lost. Deadlines are turned
into the kernel's milliseconds again after every wake-up.

### Not supported

- **Cancellation.** `pthread_cancel` returns `ENOSYS`; the other
  cancellation calls do nothing.
- **Sharing between processes.** `PTHREAD_PROCESS_SHARED` gives
  `ENOTSUP`, `sem_init` with `pshared` gives `ENOSYS`, and named semaphores
  (`sem_open`) give `ENOSYS`: futexes are per process.
- **`fork`** goes on with the calling thread only, as POSIX says; the
  `pthread_atfork` handlers run around it (`posix.md`, "POSIX.1-1990").

### An example

```c
#include <pthread.h>
#include <stdio.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static long total;

static void *work(void *arg)
{
    for (int i = 0; i < 1000; i++) {
        pthread_mutex_lock(&lock);
        total += (long)arg;
        pthread_mutex_unlock(&lock);
    }
    return NULL;
}

int main(void)
{
    pthread_t t[4];
    for (long i = 0; i < 4; i++)
        pthread_create(&t[i], NULL, work, (void *)(i + 1));
    for (int i = 0; i < 4; i++)
        pthread_join(t[i], NULL);
    printf("%ld\n", total);             /* 10000 */
    return 0;
}
```

Every POSIX app links against `libc.so`, so nothing more is needed: no
`-lpthread` (the devkit's `leptos-cc` ignores it, as it does `-lm`,
`-ldl` and `-lrt`).

---

## 5. Tests

| Test | Checks |
|---|---|
| `threadtest` (native) | kernel threads: futex locks and timeouts, FS base, a message waking a thread in `receive`, calls from two threads to one server, a file read from a thread, `exit`, a fault, `kill` and the main thread ending first, static `__thread` |
| `dyntest` | thread-locals in a program and in `libdyn3.so`, through `ld.so`, in a second thread |
| `dltest` | `dlopen` of a library with thread-locals while another thread waits: the main thread, that thread and a thread made afterwards each get their own copy, starting from the initial values |
| `posixtest` | four threads at once: their own `errno` and `strtok`, malloc, stdio, number formatting and files side by side |
| `pthreadtest` | every area in section 4, one PASS line each |

## 6. Files

- Kernel: `src/kernel/process/sched.c` and `sched.h`, `waitq.h`,
  `process.c` (threads, `setup_tls`), `futex.c`, `ipc.c`, `syscall.c`,
  `elf.c`; `src/include/rat/abi.h` (calls 35–40).
- Loader: `src/user/ldso/ldso.c` (TLS layout and relocations, `tls_new`),
  `src/user/lib/ldso_api.h`.
- C library: `tools/build-newlib.sh`, `src/user/posix/lock.c`,
  `thread.c`, `pthread_sync.c`, `dlfcn.c`, `syscalls.c`;
  `src/user/posix/include/pthread.h`, `semaphore.h`, `sched.h`,
  `sys/_pthreadtypes.h`; `src/user/lib/rat.h` (`rat_mutex`,
  `RAT_PER_THREAD`, the system call wrappers).
