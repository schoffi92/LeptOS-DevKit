/*
 * host.h: one Linux, many windows. The Linux runs in a process of its own in
 * the background (linux --host); each window and command is a `linux` that
 * talks to it over TCP on 127.0.0.1, as LeptOS has no local sockets. Anybody
 * on the computer can connect there, so who does must know the secret in the
 * file `run`, which only the user can read.
 */
#ifndef HOST_H
#define HOST_H

#include <stddef.h>

#define WINDOWS_MAX 10
#define SOCKETS     15          /* for windows and Linux's TCP together (32 descriptors in all) */

/* What a window says first; the answer is one byte, PROTO_VERSION. */
struct knock { char magic[8]; char secret[64]; };
#define KNOCK "LINUXWIN"

/* In the host. First of all: only one may start, or two would make the disk.
   A descriptor, to be closed when the disk is open (which locks that), or < 0. */
int host_lock(const char *folder);
/* Before the machine runs. `folder`: where `run` and `log` go. */
int host_prepare(const char *folder);
void host_received(const void *p, size_t n);    /* from the guest: for link_device */
int host_windows(void);                         /* sockets of windows now */
int host_was_ready(void);

/* In a window: a connection to the running host. -1: there is none (yet).
   -2: it is of another version. */
int host_reach(const char *folder);
int host_runs(const char *folder);              /* or starts, or ends */

#endif
