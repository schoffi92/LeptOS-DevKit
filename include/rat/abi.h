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
                               (root only). Never returns on success. */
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
};

/* receive's timeout for "only if a message is already there". */
#define RAT_RECEIVE_POLL (~0ull)

/* SYS_WAIT flags */
#define RAT_WAIT_NOHANG 1           /* RAT_EAGAIN instead of waiting */


/* mprotect's protections. Pages are always readable (x86 cannot have
   write-only or execute-only pages), so RAT_PROT_READ is implied. */
#define RAT_PROT_READ  1
#define RAT_PROT_WRITE 2
#define RAT_PROT_EXEC  4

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

/* One live process, as procstat reports it. */
struct rat_procinfo {
    uint64_t pid;
    uint64_t ppid;              /* the parent's pid, 0 if the kernel started it */
    uint32_t uid, gid;          /* who it acts for */
    uint32_t state;             /* 0 running, 1 exiting, 2 zombie */
    uint32_t flags;             /* RAT_PROC_SUSPENDED: spawned, not started yet */
    char     name[16];
    uint64_t cpu_ticks;         /* timer ticks that found it running (see below) */
};

#define RAT_PROC_SUSPENDED 1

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
   block in one place, so the one place watches both. */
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
};

/* Create the child but do not run it yet: the parent gets its pid, can
   prepare things for it (hand it open files), then calls resume(pid). If
   the parent ends first, the child is started anyway. */
#define RAT_SPAWN_SUSPENDED 1

/* The child acts for uid/gid instead of the parent's identity. Only root
   may ask (it could become anyone anyway); the child never runs, not even
   for a moment, as root. This is how init starts a user's programs. */
#define RAT_SPAWN_AS 2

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
