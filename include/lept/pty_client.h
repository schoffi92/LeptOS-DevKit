#pragma once

/*
 * Client side of the pseudo-terminal service (protocol: rat/pty.h).
 * Each function returns >= 0 or a RAT_E* code. Handles belong to the
 * calling process.
 */

#include <stddef.h>
#include <stdint.h>
#include <rat/pty.h>

#ifdef __cplusplus
extern "C" {
#endif

int64_t pty_create(uint32_t *master, uint32_t *slave);

/* A pipe between processes (see PTY_PIPE): its read and write ends, read
   and written with pty_read/pty_write, granted and closed like the rest. */
int64_t pty_pipe(uint32_t *read_end, uint32_t *write_end);
/* An end of the named pipe (volume, inode): the write end or the read end.
   Waits for the other side unless nowait (then a writer with no reader
   gets RAT_ENXIO). */
int64_t pty_fifo(uint64_t volume, uint64_t inode, int write, int nowait, uint32_t *end);

/* At most PTY_DATA_MAX bytes per call. A slave read waits for input (one
   line in canonical mode); a master read never waits (RAT_EAGAIN). 0 is
   the end of file. */
int64_t pty_read(uint32_t handle, void *buf, size_t len);
/* The same, but RAT_EAGAIN instead of waiting (slave ends; see PTY_NOWAIT). */
int64_t pty_read_nowait(uint32_t handle, void *buf, size_t len);
/* The same for poll(): in raw mode with VMIN 0 "nothing typed" is RAT_EAGAIN
   too, not 0, so 0 always is an end of file (PTY_POLL). */
int64_t pty_read_poll(uint32_t handle, void *buf, size_t len);
/* Would a write go in without waiting? 0, or RAT_EAGAIN: full. */
int64_t pty_can_write(uint32_t handle);

/* Writes everything (in pieces of PTY_DATA_MAX); a slave write may wait
   for the master to read. Returns the bytes written. */
int64_t pty_write(uint32_t handle, const void *buf, size_t len);

int64_t pty_getattr(uint32_t handle, struct pty_attr *attr);
int64_t pty_setattr(uint32_t handle, const struct pty_attr *attr);
/* With pty_request.flags (PTY_FORCE: a background caller that ignores or
   blocks SIGTTOU). */
int64_t pty_write_flags(uint32_t handle, const void *buf, size_t len, uint32_t flags);
int64_t pty_setattr_flags(uint32_t handle, const struct pty_attr *attr, uint32_t flags);
/* Job control (PTY_SESSION, SETCTTY, SETPGRP, GETPGRP, GETSID, NOTTY):
   pid is the session leader or process group; the answer, or RAT_E*. */
int64_t pty_ctl(uint32_t op, uint32_t handle, uint64_t pid, uint32_t flags);
int64_t pty_grant(uint32_t handle, uint64_t pid);
int64_t pty_close(uint32_t handle);

/* Master ends: send this process PTY_MSG_OUTPUT when output arrives. */
int64_t pty_notify(uint32_t handle);

/* The resize count (pty_reply.winch) in the pty service's last reply: after
   a read or getattr, how many times that pty's rows/cols have changed. */
uint32_t pty_last_winch(void);

#ifdef __cplusplus
}
#endif
