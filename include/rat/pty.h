#pragma once

#include <stdint.h>

/*
 * Protocol of the pseudo-terminal service (registered as "pty").
 *
 * A pseudo-terminal is a pair of ends with a "line discipline" between:
 *
 *   terminal (master)  --keys-->   line discipline  --input-->  program (slave)
 *                      <--output-- (echo, \n -> \r\n) <-output--
 *
 * The master end belongs to whoever shows the terminal (the terminal
 * window); the slave end becomes a program's stdin, stdout and stderr.
 *
 * The line discipline, set with PTY_SETATTR (struct pty_attr, the same
 * layout as struct termios):
 *   ICANON on   input is collected into lines: Backspace edits the line,
 *               Enter finishes it, Ctrl-D at the start of a line is end of
 *               file. A read returns at most one line.
 *   ICANON off  "raw": every byte is passed on at once (editors, games).
 *   ECHO        typed characters are shown (written back to the master).
 *   ICRNL       Enter (\r) arrives as \n.
 *   OPOST+ONLCR output \n becomes \r\n (a terminal needs both).
 *   ISIG        Ctrl-C, Ctrl-\ and Ctrl-Z send SIGINT, SIGQUIT and SIGTSTP
 *               to the foreground process group (see below), and throw
 *               away what was typed and not read yet (unless NOFLSH).
 *
 * Ends are reached through handles, as in the filesystem server: numbered
 * per process, looked up by (caller pid, number), copied to a suspended
 * child with PTY_GRANT, dropped when their process ends.
 *
 * Waiting: a slave read with nothing to read waits for input (its answer
 * comes later); a slave write into a full output buffer waits for the
 * master to read. The master never waits: a read with nothing there
 * answers RAT_EAGAIN. A master that asked with PTY_NOTIFY gets a
 * PTY_MSG_OUTPUT message when output arrives after its buffer was empty
 * (and when the last slave end closes), so it can wait for its mailbox.
 *
 * In raw mode, VMIN 0 makes a slave read return 0 at once when there is
 * nothing to read; VMIN >= 1 waits for at least one byte. VTIME is not
 * supported (no timers in the service).
 * A slave read with PTY_NOWAIT in flags never waits: where it would, it
 * answers RAT_EAGAIN (in any mode; in canonical mode until a whole line is
 * there). poll() and O_NONBLOCK reads in the POSIX layer use it. With
 * PTY_POLL too, VMIN 0 and nothing to read is RAT_EAGAIN as well: poll()
 * must tell it from an end of file.
 * A write (slave end or pipe) with PTY_NOWAIT takes what fits, and answers
 * RAT_EAGAIN if nothing does. With no data it only asks: 0 if at least
 * PTY_PIPE_ATOMIC bytes fit, else RAT_EAGAIN.
 * When all master handles are closed, slave reads return 0 (end of file)
 * and writes RAT_EIO; when all slave handles are closed and the output is
 * read, master reads return 0.
 */

/*
 * Job control. A terminal may belong to a session (rat/abi.h's
 * SYS_PROCCTL): the terminal window says so for the program it starts
 * (PTY_SESSION, from the master end), or a session leader takes a
 * terminal that has none (PTY_SETCTTY, from a slave end: TIOCSCTTY).
 * One process group of the session is in the foreground (PTY_SETPGRP:
 * tcsetpgrp; at first the leader's). Then:
 *   - ISIG's keys signal the foreground group, and a resize (rows, cols
 *     in PTY_SETATTR) sends it SIGWINCH;
 *   - a process of the session in another group, a background job, that
 *     reads, or writes with TOSTOP, or sets the attributes, is answered
 *     RAT_EBACKGROUND: the C library then sends SIGTTIN / SIGTTOU to its
 *     group (which stops it), or, if it ignores or blocks that signal,
 *     reads fail (EIO) and writes go on (asking again with PTY_FORCE);
 *   - when the last master end closes (the window is gone), the session
 *     leader and the foreground group get SIGHUP (and SIGCONT).
 * A slave read that waits is answered RAT_EINTR when a signal handler of
 * the reader must run (the kernel's RAT_MSG_CANCEL).
 */

/*
 * Pipes (PTY_PIPE) live here too: a byte stream between processes with no
 * line discipline, for the shell's `a | b`. handle is the read end,
 * handle2 the write end; both are granted to children like terminal ends.
 * A read with nothing there waits (PTY_NOWAIT: RAT_EAGAIN), and returns 0
 * once every write end is closed; a write into a full pipe waits, and
 * fails with RAT_EPIPE once every read end is closed. Writes of at most
 * PTY_PIPE_ATOMIC bytes are never split. PTY_GETATTR, PTY_SETATTR and
 * PTY_NOTIFY do not apply to them (RAT_EINVAL): a pipe is not a terminal.
 */
#define PTY_PIPE_ATOMIC 512         /* PIPE_BUF */
#define PTY_MAX_CANON   255         /* a typed line (ptyd's LINE_MAX, less its newline) */
#define PTY_MAX_INPUT   4096        /* bytes typed and not read yet (ptyd's RING) */

#define PTY_DATA_MAX 1024           /* bytes per read or write call */

/* The flags and c_cc indexes the service understands; the same values as
   in <sys/termios.h> (the POSIX layer checks that they agree). */
#define PTY_ISIG    0x0001          /* lflag */
#define PTY_ICANON  0x0002
#define PTY_ECHO    0x0008
#define PTY_ECHOE   0x0010
#define PTY_ECHONL  0x0040
#define PTY_ICRNL   0x0100          /* iflag */
#define PTY_OPOST   0x0001          /* oflag */
#define PTY_ONLCR   0x0004
#define PTY_B38400  0x000F          /* cflag: the line speed (stored only) */
#define PTY_CS8     0x0030          /*   8-bit characters */
#define PTY_CREAD   0x0080          /*   receiver on */
#define PTY_NOFLSH  0x0080
#define PTY_TOSTOP  0x0100
#define PTY_VINTR   0               /* cc */
#define PTY_VQUIT   1
#define PTY_VERASE  2
#define PTY_VEOF    4
#define PTY_VTIME   5
#define PTY_VMIN    6
#define PTY_VSUSP   10

enum pty_op {
    PTY_CREATE  = 1,    /* -> handle = master end, handle2 = slave end */
    PTY_READ    = 2,    /* handle, length -> data */
    PTY_WRITE   = 3,    /* handle, data -> bytes taken */
    PTY_GETATTR = 4,    /* handle -> attr */
    PTY_SETATTR = 5,    /* handle, attr */
    PTY_GRANT   = 6,    /* handle, pid: a copy for that process, same number;
                           only for the caller's own child (RAT_EPERM) */
    PTY_CLOSE   = 7,    /* handle */
    PTY_NOTIFY  = 8,    /* handle (a master end): send me PTY_MSG_OUTPUT */
    PTY_PIPE    = 9,    /* -> handle = read end, handle2 = write end */
    PTY_SESSION = 10,   /* handle (a master end), pid: a session leader ->
                           the terminal's session, its group in front */
    PTY_SETCTTY = 11,   /* handle (a slave end): the caller, a session
                           leader, takes the terminal (RAT_EPERM if it
                           belongs to another session) */
    PTY_SETPGRP = 12,   /* handle (slave), pid: that process group of the
                           session to the foreground */
    PTY_GETPGRP = 13,   /* handle -> the foreground group (RAT_ENOENT: none) */
    PTY_GETSID  = 14,   /* handle -> the session (RAT_ENOENT: none) */
    PTY_NOTTY   = 15,   /* handle (slave): the caller's session gives the
                           terminal up */
    PTY_FIFO    = 16,   /* volume, inode (a named pipe, FS_TYPE_FIFO), flags
                           PTY_FIFO_WRITE or not, PTY_NOWAIT -> handle: the
                           read or write end of the FIFO's pipe. Its two
                           ends meet here: a reader waits for a writer and
                           the other way round. PTY_NOWAIT: a reader gets
                           its end at once, a writer with no reader
                           RAT_ENXIO. The pipe goes when the last end
                           closes, and its bytes with it */
};

#define PTY_NOWAIT 1                /* pty_request.flags */
#define PTY_FORCE  2                /* a background writer that ignores or
                                       blocks SIGTTOU: do it anyway */
#define PTY_FIFO_WRITE 4            /* PTY_FIFO: the write end */
#define PTY_POLL   8                /* PTY_READ, with PTY_NOWAIT: for poll() */

/* = struct termios, plus the window size. */
struct pty_attr {
    uint32_t iflag, oflag, cflag, lflag;
    uint8_t cc[32];
    uint16_t rows, cols;            /* the terminal's size in characters */
};

struct pty_request {
    uint32_t op;
    uint32_t handle;
    uint32_t length;                /* PTY_READ: room; PTY_WRITE: data after us */
    uint32_t flags;                 /* PTY_READ, PTY_WRITE: PTY_NOWAIT, ... */
    uint64_t pid;                   /* PTY_GRANT */
    struct pty_attr attr;           /* PTY_SETATTR */
    uint64_t volume, inode;         /* PTY_FIFO: which named pipe */
};

struct pty_reply {
    int64_t status;                 /* >= 0 (bytes for read/write) or RAT_E* */
    uint32_t handle, handle2;       /* PTY_CREATE, PTY_PIPE */
    struct pty_attr attr;           /* PTY_GETATTR */
    uint32_t winch;                 /* every reply about a pty: how many times its
                                       rows/cols have changed (so a reader learns
                                       of a resize: the POSIX layer's SIGWINCH) */
    uint32_t reserved;
};

/* pty -> master's process, when output arrives (data: uint32_t handle of
   the master end, as numbered for that process). */
#define PTY_MSG_OUTPUT 0x300
