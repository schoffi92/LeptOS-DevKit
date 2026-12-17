#pragma once

/*
 * <poll.h> - wait until one of several descriptors is ready. Sockets are
 * asked of netd (NET_POLL, the same bits); files, terminals and the
 * console always count as ready.
 */

#define POLLIN      0x001
#define POLLPRI     0x002
#define POLLOUT     0x004
#define POLLERR     0x008
#define POLLHUP     0x010
#define POLLNVAL    0x020
#define POLLRDNORM  0x040
#define POLLRDBAND  0x080
#define POLLWRNORM  0x100
#define POLLWRBAND  0x200

typedef unsigned int nfds_t;

struct pollfd {
    int   fd;
    short events;
    short revents;
};

#ifdef __cplusplus
extern "C" {
#endif

int poll(struct pollfd *fds, nfds_t n, int timeout_ms);    /* -1: forever */

#ifdef __cplusplus
}
#endif
