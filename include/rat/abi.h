#pragma once

/*
 * The LeptOS ABI: everything the kernel and user programs must agree on.
 * Included by both sides, so the numbers can never drift apart.
 *
 * System call convention (int 0x80):
 *   rax = system call number, rdi = first argument, rsi = second argument
 *   result in rax: >= 0 on success, a negative RAT_E* code on failure
 */

#include <stdint.h>

enum rat_syscall {
    SYS_EXIT     = 0,   /* exit(code)                          never returns */
    SYS_WRITE    = 1,   /* write(buffer, length)           ->  bytes written */
    SYS_GETPID   = 2,   /* getpid()                        ->  own pid */
    SYS_SLEEP    = 3,   /* sleep(milliseconds)             ->  0
                           (0: yield, let other ready threads run first) */
    SYS_SEND     = 4,   /* send(pid, &message)             ->  0 */
    SYS_RECEIVE  = 5,   /* receive(&message, timeout_ms or 0 = forever) -> sender's pid
                           (RAT_RECEIVE_POLL: do not wait, RAT_ETIMEOUT if empty) */
    SYS_REGISTER = 6,   /* register(name)                  ->  0
                           (root: any name; others: only "@..." names,
                           RAT_EPERM otherwise; 8 names a process) */
    SYS_LOOKUP   = 7,   /* lookup(name)                    ->  pid */
    SYS_KLOG_READ = 8,  /* klog_read(&request)  (root or group log) ->  bytes copied */
    SYS_IRQ_ACK  = 9,   /* irq_ack(irq): driver is done, unmask the IRQ -> 0 */

    /* Request/reply calls, for data of any size (up to RAT_CALL_MAX). */
    SYS_CALL     = 10,  /* call(server, &rat_call)  (blocks) ->  reply bytes */
    SYS_ACCEPT   = 11,  /* accept(&rat_accept)      (blocks) ->  client pid */
    SYS_REPLY    = 12,  /* reply(client, &rat_reply)         ->  0
                           (client: a pid, or RAT_REPLY_TO_THREAD | tid) */

    SYS_KLOG_SUBSCRIBE = 13, /* get RAT_MSG_KLOG notices about new kernel log
                                text (root or group log; one subscriber) */

    SYS_SPAWN    = 14,  /* spawn(&rat_spawn): start a program -> child pid */
    SYS_WAIT     = 15,  /* wait(child pid, flags) -> exit code 0..255; pid 0:
                               any child -> pid << 8 | exit code. Blocks
                               unless flags has RAT_WAIT_NOHANG, then
                               RAT_EAGAIN while it runs; RAT_ENOPROC: no
                               such child (or none at all) */

    SYS_MMAP     = 16,  /* mmap(address or 0, length): zeroed rw- pages -> address */
    SYS_MUNMAP   = 17,  /* munmap(address, length)       -> 0 */
    SYS_CLOCK    = 18,  /* clock()                        -> nanoseconds since boot */

    /* Shared memory: pages several processes map at once. */
    SYS_SHM_CREATE = 19,    /* shm_create(size, &rat_shm): create + map -> 0 */
    SYS_SHM_GRANT  = 20,    /* shm_grant(&rat_shm_grant): let a process map it -> 0 */
    SYS_SHM_MAP    = 21,    /* shm_map(id, &rat_shm or 0) -> address (and size) */
    SYS_SHM_UNMAP  = 22,    /* shm_unmap(address)         -> 0 */

    SYS_WATCH      = 23,    /* watch(pid): RAT_MSG_EXITED when it ends -> 0 */

    /* Who a process is: a user and a group, inherited by children. */
    SYS_GETCRED    = 24,    /* getcred() -> uid | gid << 32 */
    SYS_SETCRED    = 25,    /* setcred(uid, gid) -> 0; only root (uid 0) may
                               change them, and a change is for good */
    SYS_RESUME     = 26,    /* resume(child pid): start a child spawned with
                               RAT_SPAWN_SUSPENDED -> 0 */
    SYS_PROCSTAT   = 27,    /* procstat(&rat_procstat): the live process list
                               and a few system totals -> processes written */
    SYS_POWER      = 28,    /* power(action): reboot/off/halt the machine
                               (root only). Never returns on success, but
                               for RAT_POWER_BUTTON, which only asks */
    SYS_KILL       = 29,    /* kill(pid): end a process -- yours (same uid) or,
                               for root, any -> 0, or RAT_ENOPROC / RAT_EPERM */
    SYS_DMA_ALLOC  = 30,    /* dma_alloc(size, &rat_dma): physically-contiguous,
                               cache-disabled memory for a device, with its
                               physical address -> 0. Drivers only. */
    SYS_DETACH     = 31,    /* detach(child pid): "I will not wait for it" --
                               its child slot is free at once, and it frees
                               itself when it ends -> 0, or RAT_ENOPROC */
    SYS_GETRANDOM  = 32,    /* getrandom(buffer, length): fill it with
                               cryptographic-quality random bytes (at most
                               RAT_GETRANDOM_MAX) -> length. Never blocks. */
    SYS_MPROTECT   = 33,    /* mprotect(address, length, RAT_PROT_*): change
                               what the program may do with its own pages
                               (read; read+write; read+execute) -> 0. Never
                               write and execute together (W^X). */
    SYS_DISPLAY_GEOMETRY = 34, /* display_geometry(width, height, pitch): the
                               display server says how big the picture in
                               the boot framebuffer is now (a scaled screen
                               mode), so a kernel panic is drawn to fit
                               -> 0. The display server only. */

    /* Threads (docs/threads.md). The fourth argument goes in rcx. */
    SYS_THREAD_CREATE = 35, /* thread_create(entry, stack top, arg, tls): a new
                               thread runs entry(arg) on that stack (16-byte
                               aligned; entered as if called, and must end
                               with thread_exit), its FS base at tls -> tid */
    SYS_THREAD_EXIT = 36,   /* thread_exit(code): the calling thread ends; the
                               last one ends the process with code. Never
                               returns. (exit ends every thread.) */
    SYS_FUTEX_WAIT  = 37,   /* futex_wait(&word, expected, timeout ms or 0):
                               sleep while the 32-bit word == expected, until
                               futex_wake -> 0, RAT_EAGAIN (it was not), or
                               RAT_ETIMEOUT */
    SYS_FUTEX_WAKE  = 38,   /* futex_wake(&word, n): wake up to n threads
                               sleeping on it -> how many */
    SYS_SET_FS_BASE = 39,   /* set_fs_base(address): this thread's FS segment
                               base, for thread-local storage -> 0 */
    SYS_GETTID      = 40,   /* gettid() -> this thread's id (the main
                               thread's is the pid) */
    SYS_BOOT_MODULE = 41,   /* boot_module(&rat_boot_module): a file GRUB
                               loaded (or the kernel command line): its name,
                               its size and bytes of it -> bytes copied;
                               RAT_ENOENT past the last. Root only */
    SYS_PARENT      = 42,   /* parent(pid) -> its parent's pid, 0 if the
                               kernel started it or its parent is gone;
                               RAT_ENOPROC if there is no such process. For
                               servers: a handle grant goes only to the
                               caller's own child */
    SYS_CRASH       = 43,   /* crash(op, buffer, length), root only:
                               RAT_CRASH_READ -> the crash record from the
                               last boot, its length (0: none), up to length
                               bytes copied; RAT_CRASH_FORGET -> 0, it is
                               saved; RAT_CRASH_PANIC: a test panic,
                               RAT_CRASH_FAULT: a test page fault in the
                               kernel; neither returns */
    SYS_HWINFO      = 44,   /* hwinfo(kind, index, buffer, length), root
                               only: the machine as the kernel knows it
                               (rat/hwinfo.h) -> the item's size, up to
                               length bytes copied; RAT_ENOENT past the
                               last */

    /* Signals (rat/signal.h, docs/signals.md). */
    SYS_SIGACTION   = 45,   /* sigaction(sig, &new or 0, &old or 0): this
                               process's action for sig -> 0. SIGKILL and
                               SIGSTOP keep theirs (RAT_EINVAL) */
    SYS_SIGPROCMASK = 46,   /* sigprocmask(how, set): the calling thread's
                               blocked set, RAT_SIG_BLOCK / UNBLOCK /
                               SETMASK -> the set before (SIGKILL and
                               SIGSTOP are never blocked) */
    SYS_SIGPENDING  = 47,   /* sigpending() -> the signals waiting for this
                               thread or its process */
    SYS_SIGSUSPEND  = 48,   /* sigsuspend(set): block only set, wait for a
                               signal that runs a handler -> RAT_EINTR once it
                               has run (the old set is back) */
    SYS_SIGRETURN   = 49,   /* sigreturn(): from a handler, through its
                               restorer: the registers and the blocked set
                               as the frame says. Never returns */
    SYS_SIGSEND     = 50,   /* sigsend(pid, sig): send a signal -- to your
                               own processes (same uid) or, for root, any;
                               sig 0 only checks -> 0, RAT_ENOPROC / EPERM.
                               pid as a signed number: -g the group g, 0
                               our own group, -1 every process we may
                               signal but init, drivers and ourselves */
    SYS_ITIMER      = 51,   /* itimer(&rat_itimer new or 0, &old or 0): this
                               process's real-time timer, SIGALRM when it
                               runs out (alarm, setitimer) -> 0 */
    SYS_PROCCTL     = 52,   /* procctl(op, pid, arg): process groups and
                               sessions, the parent, and a suspended
                               child's signals (RAT_PROC_* below) */
    SYS_SIGWAIT     = 53,   /* sigwait(set, &rat_siginfo or 0, timeout_ms):
                               wait for one of set (blocked, as a rule) to
                               be pending for this thread or its process,
                               and take it -> the signal; RAT_EAGAIN when
                               the time is up (~0: never; 0: only look),
                               RAT_EINTR if another signal's handler must
                               run */
    SYS_FORK        = 54,   /* fork(): a copy of the caller, its memory
                               shared copy-on-write, only the calling
                               thread; suspended until resume(pid) ->
                               the child's pid (in the child, once
                               resumed: 0). RAT_EPERM for a driver */
    SYS_EXEC        = 55,   /* exec(&rat_exec): the caller runs another
                               program, as the same process. Returns only
                               on failure (nothing changed then):
                               RAT_EINVAL not a program, RAT_ENOSPC out of
                               memory, RAT_EPERM for a driver. With a
                               set-ID grant (SYS_SETID_GRANT) for the
                               image, the new program runs with its IDs */
    SYS_GETIDS      = 56,   /* getids(&rat_ids): the real, effective and
                               saved user and group IDs -> 0 */
    SYS_SETIDS      = 57,   /* setids(RAT_SET_*, id) -> 0: POSIX's setuid,
                               setgid, seteuid, setegid (rules there);
                               RAT_EPERM when not allowed */
    SYS_SETID_GRANT = 58,   /* setid_grant(&rat_setid_grant): root only.
                               Process pid's next exec, if its image lies
                               in a read-only mapping of shared memory
                               object `shm` (which the caller made), takes
                               these effective (and saved) IDs: the
                               set-user-ID helper's answer (sudod) -> 0 */
    SYS_CPUINFO     = 59,   /* cpuinfo(index, &rat_cpu): processor index
                               (rat/cpuinfo.h) -> 0; RAT_ENOENT past the
                               last */
    SYS_IRQINFO     = 60,   /* irqinfo(index, &rat_irq): the index-th
                               interrupt in use (rat/cpuinfo.h) -> 0;
                               RAT_ENOENT past the last */
    SYS_VM          = 61,   /* vm(op, address, length, arg): reserved
                               address space (RAT_VM_* below) -> an address
                               or 0 */
    SYS_SIGALTSTACK = 62,   /* sigaltstack(&new or 0, &old or 0): this
                               thread's stack for handlers that ask for it
                               (rat/signal.h) -> 0; RAT_EPERM while a
                               handler runs on it */
    SYS_HVM         = 63,   /* hvm(op, ...): virtual machines
                               (rat/hvm.h) */
};

/* SYS_GETIDS: who a process is. The effective IDs are what every
   permission check uses (services learn them, SYS_GETCRED returns them);
   the real ones say who started it; the saved ones what a set-user-ID
   program may return to. */
struct rat_ids {
    uint32_t ruid, euid, suid;
    uint32_t rgid, egid, sgid;
    uint32_t secure;        /* 1: this program was started set-ID (a
                               grant applied at its exec or spawn): its
                               environment is its caller's, so startup
                               believes none of the POSIX layer's own
                               variables in it (Linux's AT_SECURE) */
    uint32_t reserved;
};

/* SYS_SETIDS operations. */
#define RAT_SET_UID  1          /* setuid: root sets all three user IDs;
                                   others set the effective one to their
                                   real or saved one */
#define RAT_SET_GID  2          /* setgid: the same for the group IDs (a
                                   process whose effective user is root
                                   sets all three) */
#define RAT_SET_EUID 3          /* seteuid: only the effective user ID */
#define RAT_SET_EGID 4          /* setegid: only the effective group ID */

#define RAT_NO_ID 0xFFFFFFFFu   /* rat_setid_grant: this ID stays (never
                                   a real ID: SYS_SETCRED/SETIDS refuse it) */

struct rat_setid_grant {
    uint64_t pid;
    uint64_t shm;           /* the shared memory object holding the image */
    uint32_t uid, gid;      /* the new effective IDs, or RAT_NO_ID */
    uint64_t size;          /* the file's size: the image is the whole
                               object's mapping from its start, this long */
};

/* SYS_PROCCTL operations. pid 0 is the caller. A process group is the
   processes sharing a pgid (a shell's job); a session the groups sharing
   a sid (a login, or a terminal). A spawned child starts in its parent's
   group and session; a process the kernel starts leads its own. */
#define RAT_PROC_GETPGID   0    /* -> pgid */
#define RAT_PROC_SETPGID   1    /* (pid: us or a child of ours, in our
                                   session; arg: an existing group of the
                                   session, or 0 / pid itself: a new one) */
#define RAT_PROC_GETSID    2    /* -> sid */
#define RAT_PROC_SETSID    3    /* (pid: us, or a child not started yet):
                                   a new session and group, led by it ->
                                   sid; RAT_EPERM if it leads a group */
#define RAT_PROC_GETPPID   4    /* -> the parent's pid (1 once it has gone) */
#define RAT_PROC_SIGDEFAULT 5   /* (a child not started yet, arg: a set):
                                   those signals back to their default */
#define RAT_PROC_SIGMASK   6    /* (a child not started yet, arg: a set):
                                   the blocked set it starts with */
#define RAT_PROC_TKILL     7    /* (pid: a thread id of our own process,
                                   arg: a signal, 0 only checks): to that
                                   thread (pthread_kill) */
#define RAT_PROC_GETAFFINITY 8  /* (pid: a thread id, 0 the caller) -> the
                                   processors it may run on, a bit each
                                   (docs/smp.md) */
#define RAT_PROC_SETAFFINITY 9  /* (pid: a thread id, 0 the caller; arg:
                                   the processors, a bit each) -> 0;
                                   RAT_EINVAL if none of them runs tasks.
                                   Another process's thread: same user, or
                                   root */
#define RAT_PROC_GETCPU    10   /* -> the processor the caller runs on */
#define RAT_PROC_GETPATH   11   /* (pid, arg: a buffer of RAT_PROC_PATH_MAX
                                   bytes) -> the length of the program file
                                   spawn or exec named, written 0-terminated
                                   (0: none given); same user, or root.
                                   fork keeps it, exec replaces it */
#define RAT_PROC_PATH_MAX  128
#define RAT_PROC_SETRT     12   /* (pid: a thread id, 0 the caller; arg: 0 to
                                   RAT_RT_MAX) -> 0. Above 0 the thread is
                                   urgent: it runs before all with less, and
                                   at once when it wakes, but only for part of
                                   the time (docs/smp.md). Root only. Children,
                                   new threads and exec start with 0 */
#define RAT_PROC_GETRT     13   /* (pid: a thread id, 0 the caller) -> its level */
#define RAT_RT_MAX         3
#define RAT_PROC_JOIN      14   /* (pid: a child not started yet; arg: a
                                   process): the child joins that process's
                                   session and group. Root only (sudod: the
                                   program belongs to the caller's terminal) */
#define RAT_PROC_JOINED    15   /* (pid: a process JOIN was used on, not
                                   started yet) -> the process it joined;
                                   RAT_ENOENT if there is none (ptyd: who
                                   may give it a terminal) */
#define RAT_PROC_INSESSION 16   /* (pid: a group; arg: a session) -> 0 if a
                                   running process of the group is in that
                                   session, else RAT_ENOENT */

/* SYS_CRASH operations (the kernel's crash.c; crashsave). */
#define RAT_CRASH_READ   0
#define RAT_CRASH_FORGET 1
#define RAT_CRASH_PANIC  2
#define RAT_CRASH_FAULT  3
#define RAT_CRASH_MAX    (16 * 1024)    /* a record is at most this long */

/* receive's timeout for "only if a message is already there". */
#define RAT_RECEIVE_POLL (~0ull)

/* SYS_WAIT flags */
#define RAT_WAIT_NOHANG 1           /* RAT_EAGAIN instead of waiting */
#define RAT_WAIT_STATUS 2           /* a POSIX wait status instead of the code
                                       (exit code << 8, or the signal that
                                       ended it, 0x7f | sig << 8 for a stop,
                                       0xffff for a continue); pid 0: pid << 16
                                       | status */
#define RAT_WAIT_UNTRACED 4         /* also report a child that stopped */
#define RAT_WAIT_CONTINUED 8        /* also report one that was continued */
#define RAT_WAIT_PGROUP 16          /* pid is a process group (0: ours): any
                                       child in it, answered as for pid 0 */


/* mprotect's protections. Pages are always readable (x86 cannot have
   write-only or execute-only pages), so RAT_PROT_READ is implied. */
#define RAT_PROT_READ  1
#define RAT_PROT_WRITE 2
#define RAT_PROT_EXEC  4

/*
 * SYS_VM: address space without memory behind it. A reserved page gets its
 * (zeroed) memory at the first access its rights allow; a program that
 * touches one when there is no memory left gets a SIGSEGV. munmap ends a
 * reservation, whole or in part; mprotect works on it too.
 *   RESERVE  a new one, rights `arg` (RAT_PROT_*, 0: no access at all), at
 *            address 0 where the kernel likes. At a given address that is
 *            taken: RAT_EEXIST, or with RAT_VM_REPLACE it takes the place
 *            of what is there -> its address
 *   PROTECT  mprotect, that also takes 0 (no access; the contents stay)
 *   DISCARD  the contents go and their memory is free; the pages stay, as
 *            zeros
 */
#define RAT_VM_RESERVE 1
#define RAT_VM_PROTECT 2
#define RAT_VM_DISCARD 3
#define RAT_VM_REPLACE 0x100                /* in RESERVE's arg */
#define RAT_VM_MAX ((uint64_t)4 << 40)      /* per call: 4 TiB */

#define RAT_GETRANDOM_MAX 65536

/* dma_alloc's result: memory the caller can use and a device can reach. The
   pages are contiguous in physical memory and cache-disabled, so what the
   driver writes the device sees, and the other way round. Freed when the
   process ends (or with munmap on `vaddr`). */
struct rat_dma {
    uint64_t size;      /* in:  bytes wanted; out: bytes mapped (whole pages) */
    uint64_t vaddr;     /* out: where it is mapped in the caller */
    uint64_t paddr;     /* out: its physical address, to give to the device */
    uint64_t flags;     /* in:  RAT_DMA_* */
};

/* For the old ISA DMA controller (8237, used by the Sound Blaster 16): it
   has 24 address lines and counts within a 64 KiB (8-bit channels) or 128
   KiB (16-bit) block, so the memory must lie below 16 MiB and not cross a
   64 KiB boundary. */
#define RAT_DMA_ISA 1

#define RAT_DMA_MAX (64 * 1024)     /* per allocation */

/* power() actions. */
#define RAT_POWER_REBOOT 0
#define RAT_POWER_OFF    1
#define RAT_POWER_HALT   2
#define RAT_POWER_BUTTON 3      /* not an action: 1 if the power button was pressed
                                   since the last time, 0 if not, RAT_ENXIO: no button */

/* One live process, as procstat reports it. */
struct rat_procinfo {
    uint64_t pid;
    uint64_t ppid;              /* the parent's pid, 0 if the kernel started it */
    uint32_t uid, gid;          /* who it acts for */
    uint32_t state;             /* 0 running, 1 exiting, 2 zombie */
    uint32_t flags;             /* RAT_PROC_SUSPENDED: spawned, not started yet */
    char     name[16];
    uint64_t cpu_ticks;         /* timer ticks that found it running (see below) */
    uint32_t cpu;               /* the processor its first thread runs or ran on */
    uint32_t threads;           /* how many threads it has */
};

#define RAT_PROC_SUSPENDED 1
#define RAT_PROC_STOPPED   2    /* stopped by SIGSTOP and friends */

/* procstat's argument: a buffer to fill (input), and the totals the kernel
   writes back (output). The process array is capped at RAT_PROCSTAT_MAX;
   `total` still counts them all, so a caller can tell it missed some. */
struct rat_procstat {
    uint64_t buffer;            /* user array of rat_procinfo (input) */
    uint64_t max;               /* how many fit in it (input) */
    uint64_t count;             /* how many were written (output) */
    uint64_t total;            /* how many processes there are (output) */
    uint64_t uptime_ns;         /* nanoseconds since boot (output) */
    uint64_t mem_total_kib;     /* usable RAM, KiB (output) */
    uint64_t mem_free_kib;      /* free RAM, KiB (output) */
    /* CPU time, sampled: each timer tick is charged to whatever was running
       when it came -- a process (its cpu_ticks), the idle task (idle_ticks),
       or the kernel's own tasks. Busy share between two calls:
       1 - (idle_ticks difference) / (ticks difference). */
    uint64_t ticks;             /* timer ticks since boot (output) */
    uint64_t idle_ticks;        /* of those, the ones that found the CPU idle (output) */
    uint64_t tick_hz;           /* ticks per second (output) */
};

#define RAT_PROCSTAT_MAX 1024   /* the most records the kernel will fill in */

struct rat_shm {            /* shm_create's result */
    uint64_t id;            /* names the object for grant and map */
    uint64_t address;       /* where it is mapped in the creator */
    uint64_t size;          /* rounded up to whole pages */
};

struct rat_shm_grant {
    uint64_t id;
    uint64_t pid;           /* who may map it */
    uint64_t read_only;     /* 1: that process gets a read-only mapping */
};

/* shm_map(id | RAT_SHM_WRITABLE, ...): map the object writable, or fail with
   RAT_EPERM if this process was granted it read-only. A server that writes
   into a buffer a client gave it maps it this way: a read-only mapping would
   only show up as a page fault in the server. */
#define RAT_SHM_WRITABLE ((uint64_t)1 << 63)

/* shm_map(id | RAT_SHM_EXEC, ...): a mapping to run code from, not to write
   to. Only for the process that made the object: a JIT compiler writes
   through its first mapping and runs from this one, so threads can run
   code while another writes more. Each mapping by itself keeps to W^X. */
#define RAT_SHM_EXEC ((uint64_t)1 << 62)

#define RAT_SHM_MAX ((uint64_t)64 << 20)    /* 64 MiB per object */

/* Where mmap(0, ...) puts memory, and the region set aside for sbrk (which
   asks for fixed addresses so the heap stays contiguous). */
#define RAT_HEAP_BASE ((uint64_t)0x100000000000)    /* 16 TiB */
#define RAT_MMAP_BASE ((uint64_t)0x200000000000)    /* 32 TiB */
#define RAT_MMAP_MAX  ((uint64_t)256 << 20)         /* per call */

enum rat_error {
    RAT_EINVAL  = -1,   /* bad argument / unknown system call */
    RAT_EFAULT  = -2,   /* a pointer the program may not use */
    RAT_ENOPROC = -3,   /* no process with that pid */
    RAT_EFULL   = -4,   /* the receiver's mailbox is full */
    RAT_ENOENT  = -5,   /* no service with that name */
    RAT_EEXIST  = -6,   /* that name is already registered */
    RAT_EPERM   = -7,   /* not allowed (e.g. not the owner of that IRQ) */
    RAT_EIO     = -8,   /* the device failed, or its data is damaged */
    RAT_ENOSPC  = -9,   /* no space left (disk full, file too big, no free inode) */
    RAT_EMSG    = -10,  /* accept: no call, but a mailbox message is waiting */
    RAT_ETIMEOUT = -11, /* receive: no message within the time given */
    RAT_EISDIR  = -12,  /* a directory where a file was expected */
    RAT_ENOTDIR = -13,  /* a file where a directory was expected */
    RAT_ENOTEMPTY = -14,/* a directory that still holds entries */
    RAT_EBADF   = -15,  /* not an open handle (of this process) */
    RAT_EACCES  = -16,  /* the permission bits do not allow it */
    RAT_EAGAIN  = -17,  /* nothing there yet: try again later (never waits) */
    RAT_ELOOP   = -18,  /* too many symbolic links while resolving a path */
    RAT_ECONNREFUSED = -19, /* network: nobody listens on that port */
    RAT_ECONNRESET   = -20, /* network: the other side broke the connection off */
    RAT_EADDRINUSE   = -21, /* network: that port is taken */
    RAT_ENAMETOOLONG = -22, /* a name longer than the filesystem allows */
    RAT_EXDEV   = -23,  /* rename/link across two filesystems */
    RAT_EROFS   = -24,  /* the filesystem is read-only */
    RAT_EMLINK  = -25,  /* the file has as many links as it can have */
    RAT_EBUSY   = -26,  /* in use by another process (a claimed device) */
    RAT_EPIPE   = -27,  /* a write into a pipe nobody reads any more */
    RAT_EINTR   = -28,  /* a signal came while it waited (its handler runs
                           next); reply: the client gave up its call */
    RAT_EBACKGROUND = -29,  /* a background process group used its terminal:
                           the C library sends SIGTTIN / SIGTTOU (rat/pty.h) */
    RAT_EDEADLK = -30,  /* waiting would never end: the other side waits
                           for us (a record lock, rat/lock.h) */
    RAT_ENXIO   = -31,  /* nobody at the other end (a FIFO opened to write
                           without waiting, with no reader) */
    RAT_EADDRNOTAVAIL = -32, /* network: that address is not ours */
};

/* Messages with this sender come from the kernel itself. No process can
   have pid 0, and the kernel fills in `sender`, so they cannot be faked. */
#define RAT_KERNEL_PID 0

/* Kernel -> driver: the driver's IRQ fired. data[0] = IRQ number. The IRQ
   stays masked until the driver calls irq_ack. */
#define RAT_MSG_IRQ 0x1000

/* Kernel -> the klog subscriber: there is new kernel log text. Read it with
   klog_read; the next notice comes after that read. */
#define RAT_MSG_KLOG 0x1001

/* Kernel -> a process that called watch(pid): that process has ended.
   data holds its pid (uint64_t). */
#define RAT_MSG_EXITED 0x1002

/* Kernel -> a server: a signal came for a client whose call it holds
   (accepted, not yet answered). data: the client's tid, then its pid
   (uint64_t each). The client still waits: if the call is only waiting
   (for input, say), answer it now with the protocol's "interrupted"
   answer (RAT_EINTR); else ignore this and answer as usual. Reply with
   RAT_REPLY_TO_THREAD | tid. */
#define RAT_MSG_CANCEL 0x1003

/* The user who may do anything (in the filesystem, and change identities). */
#define RAT_ROOT_UID 0

/* The group whose members may read the kernel log, besides root. It can
   hold kernel addresses (crash register dumps), which help an attacker. */
#define RAT_LOG_GID 4

/* A message. The kernel copies it from the sender's memory into the
   receiver's mailbox, and from there into the receiver's memory. */
#define RAT_MESSAGE_DATA 48

struct rat_message {
    uint64_t sender;    /* pid of the sender: set by the kernel, cannot be forged */
    uint64_t type;      /* meaning defined by each service's protocol */
    uint8_t data[RAT_MESSAGE_DATA];
};

_Static_assert(sizeof(struct rat_message) == 64, "rat_message must be 64 bytes");

#define RAT_NAME_MAX 16 /* service names, including the terminating 0 */

/*
 * Calls: a client sends a request and waits for the reply; the server
 * accepts requests one at a time and replies to each. The kernel copies
 * the bytes straight from one address space into the other.
 */
#define RAT_CALL_MAX (16 * 1024)

struct rat_call {           /* client side */
    uint64_t request;       /* in:  request bytes */
    uint64_t request_len;
    uint64_t reply;         /* in:  where the reply goes */
    uint64_t reply_len;     /* in:  room for it */
};

struct rat_accept {         /* server side */
    uint64_t buffer;        /* in:  where the request goes */
    uint64_t buffer_len;    /* in:  room for it */
    uint64_t request_len;   /* out: the request's full length (more than
                                    buffer_len means it was cut short) */
    uint64_t flags;         /* in:  RAT_ACCEPT_* */
    uint32_t client_uid;    /* out: who called: the kernel fills these in, */
    uint32_t client_gid;    /*      so a server can trust them */
    uint64_t timeout_ms;    /* in:  0 = wait forever; else give up after this
                                    long with RAT_ETIMEOUT (a server with
                                    timers of its own: retries, timeouts) */
    uint64_t client_tid;    /* out (with RAT_ACCEPT_TID): the calling thread */
};

/* accept also returns (with RAT_EMSG) when a mailbox message is waiting:
   for servers that must react both to calls and to messages, such as a
   driver that serves clients and gets IRQ notices. A process can only
   block in one place, so the one place watches both. Calls come first, but
   not before a RAT_MSG_EXITED that is in the mailbox already. */
#define RAT_ACCEPT_MESSAGES 1

/* accept also fills client_tid: the thread that made the call. A server
   that answers later, after accepting more calls (ptyd: a read of an empty
   pipe), replies to RAT_REPLY_TO_THREAD | client_tid: exactly that call.
   reply(pid) answers the call of that process accepted last: right for a
   server that replies before it accepts the next one, but with two threads
   of one client waiting it may answer the wrong one. (A thread id alone
   would not do: a process's first thread has the process's id.) */
#define RAT_ACCEPT_TID 2
#define RAT_REPLY_TO_THREAD ((uint64_t)1 << 62)

struct rat_reply {          /* server side */
    uint64_t buffer;        /* in:  reply bytes */
    uint64_t len;
};

/* Shared memory mappings that exec keeps, or spawn passes on, at most. */
#define RAT_EXEC_KEEP 4

/* Starting a program: the caller has the ELF file in its own memory (the
   kernel reads no files). The child gets no special rights. */
struct rat_spawn {
    uint64_t image;         /* the ELF file's bytes */
    uint64_t image_size;
    uint64_t name;          /* 0-terminated, at most 15 characters */
    uint64_t arg0, arg1;    /* arrive in the child's main(arg0, arg1) */

    /* Optional command line: `argc` 0-terminated strings, one after the
       other, in args[0..args_size). The kernel copies them onto the
       child's stack; the child then gets arg0 = argc, arg1 = argv (a
       NULL-terminated array of pointers), as main(argc, argv) expects. */
    uint64_t args;
    uint64_t args_size;     /* 0 = no command line: arg0/arg1 as given */
    uint64_t argc;

    /* Optional environment: `envc` more 0-terminated strings after the
       argc arguments, in the same block. They are placed after argv's
       NULL as a second NULL-terminated array (envp = argv + argc + 1, the
       System V layout). What they mean is the program's business. */
    uint64_t envc;

    uint64_t flags;         /* RAT_SPAWN_* */
    uint64_t uid, gid;      /* RAT_SPAWN_AS: the child's identity */

    /* The program's file, 0-terminated, at most RAT_PROC_PATH_MAX - 1
       bytes (0: not given). For a script, the script, not its
       interpreter. The kernel only keeps it, it cannot check it: the
       C library passes the file it read the image from. What uses it
       (the firewall's per-program rules) says so: see RAT_PROC_GETPATH. */
    uint64_t path;

    /* RAT_SPAWN_KEEP: shared memory mappings of the parent's that the
       child gets too, at the same addresses (0: none), as exec keeps them
       (struct rat_exec). Only read with that flag: programs built before
       it pass a struct that ends above. */
    uint64_t keep[RAT_EXEC_KEEP];
};

/* Create the child but do not run it yet: the parent gets its pid, can
   prepare things for it (hand it open files), then calls resume(pid). If
   the parent ends first, the child is started anyway. */
#define RAT_SPAWN_SUSPENDED 1

/* The child acts for uid/gid instead of the parent's identity. Only root
   may ask (it could become anyone anyway); the child never runs, not even
   for a moment, as root. This is how init starts a user's programs. */
#define RAT_SPAWN_AS 2

/* The struct has keep[]. */
#define RAT_SPAWN_KEEP 4

/*
 * exec: the calling process runs another program. The kernel builds the
 * new address space completely first -- the program, its stack with the
 * command line, the shared memory to keep -- and only then lets go of the
 * old one: on any failure the caller goes on as it was. Then the other
 * threads end, the shared memory not kept is unmapped, caught signals go
 * back to their default actions (ignored ones stay ignored; the blocked
 * set and pending signals stay), and the program starts in the calling
 * thread. What stays: the pid, parent, children, group and session, the
 * identity, the timers, the open handles in the services (they are the
 * process's, not the program's).
 */
struct rat_exec {
    uint64_t image;         /* the ELF file's bytes, as for spawn */
    uint64_t image_size;
    uint64_t name;          /* 0-terminated, at most 15 characters */
    uint64_t args;          /* the command line and environment, as for */
    uint64_t args_size;     /* spawn (required here: argc at least 1) */
    uint64_t argc;
    uint64_t envc;
    /* Shared memory mappings that stay where they are (0: none): the C
       library keeps the open file descriptions it shares with other
       processes this way. */
    uint64_t keep[RAT_EXEC_KEEP];
    uint64_t path;          /* the program's file, as for spawn (0: none) */
};

#define RAT_ARGS_MAX  4096  /* bytes of argument and environment strings */
#define RAT_ARGC_MAX  64
#define RAT_ENVC_MAX  64

/* Reading the kernel log. Offsets count bytes since boot and only grow;
   the kernel keeps the most recent 64 KiB. */
#define RAT_KLOG_READ_MAX 4096

/* boot_module: the files GRUB loaded next to the kernel, in grub.cfg's
   order ("module2 <file> <name>"), as the kernel still holds them. The
   installer copies the running system from them (procfs: /proc/boot). */
#define RAT_BOOT_CMDLINE  (~0ull)   /* index: the kernel command line instead */
#define RAT_BOOT_READ_MAX 65536     /* bytes per call, at most */

struct rat_boot_module {
    uint64_t index;         /* in:  0, 1, ... or RAT_BOOT_CMDLINE */
    uint64_t offset;        /* in:  where to start reading */
    uint64_t buffer;        /* in:  where to put the bytes (0: none, only the size) */
    uint64_t length;        /* in:  buffer size (at most RAT_BOOT_READ_MAX) */
    uint64_t size;          /* out: the whole module's size */
    char name[32];          /* out: its name, 0-terminated ("" for the cmdline) */
};

struct rat_klog_read {
    uint64_t offset;        /* in:  where to start reading */
    uint64_t buffer;        /* in:  where to put the bytes */
    uint64_t length;        /* in:  buffer size (at most RAT_KLOG_READ_MAX) */
    uint64_t next_offset;   /* out: where the next read should start */
    uint64_t lost;          /* out: bytes that were overwritten before this read */
};
