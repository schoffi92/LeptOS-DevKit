#pragma once

/*
 * <sys/socket.h> - BSD sockets, on top of netd (<rat/net.h>).
 *
 * newlib has no networking, so these headers are ours. The layout follows
 * Linux (a 16-bit sa_family, no sa_len), which most portable code expects.
 * Only IPv4 (AF_INET) works; TCP (SOCK_STREAM) and UDP (SOCK_DGRAM).
 *
 * A socket is a file descriptor: read, write, close, poll and select work
 * on it. Sockets are not passed on to programs this one starts.
 */

#include <sys/types.h>
#include <sys/_types.h>
#include <sys/uio.h>

typedef __socklen_t socklen_t;
typedef unsigned short sa_family_t;

struct sockaddr {
    sa_family_t sa_family;
    char        sa_data[14];
};

/* Room for any address (what accept and recvfrom may fill in). */
struct sockaddr_storage {
    sa_family_t ss_family;
    char        __ss_pad[126];
};

struct linger {
    int l_onoff;
    int l_linger;
};

#define AF_UNSPEC   0
#define AF_UNIX     1
#define AF_LOCAL    AF_UNIX
#define AF_INET     2
#define AF_INET6    10
#define PF_UNSPEC   AF_UNSPEC
#define PF_UNIX     AF_UNIX
#define PF_INET     AF_INET
#define PF_INET6    AF_INET6

#define SOCK_STREAM     1
#define SOCK_DGRAM      2
#define SOCK_RAW        3
#define SOCK_NONBLOCK   04000           /* with the type: start non-blocking */
#define SOCK_CLOEXEC    02000000        /* with the type: accepted (no exec here) */

#define SOL_SOCKET      1
#define SO_DEBUG        1
#define SO_REUSEADDR    2
#define SO_TYPE         3
#define SO_ERROR        4
#define SO_DONTROUTE    5
#define SO_BROADCAST    6
#define SO_SNDBUF       7
#define SO_RCVBUF       8
#define SO_KEEPALIVE    9
#define SO_OOBINLINE    10
#define SO_LINGER       13
#define SO_REUSEPORT    15
#define SO_RCVLOWAT     18
#define SO_SNDLOWAT     19
#define SO_RCVTIMEO     20
#define SO_SNDTIMEO     21
#define SO_ACCEPTCONN   30

#define SOMAXCONN       8

#define MSG_OOB         0x01
#define MSG_PEEK        0x02
#define MSG_DONTROUTE   0x04
#define MSG_TRUNC       0x20
#define MSG_DONTWAIT    0x40
#define MSG_WAITALL     0x100
#define MSG_NOSIGNAL    0x4000

#define SHUT_RD     0
#define SHUT_WR     1
#define SHUT_RDWR   2

struct msghdr {
    void         *msg_name;
    socklen_t     msg_namelen;
    struct iovec *msg_iov;
    int           msg_iovlen;
    void         *msg_control;
    socklen_t     msg_controllen;
    int           msg_flags;
};

#ifdef __cplusplus
extern "C" {
#endif

int     socket(int domain, int type, int protocol);
int     bind(int fd, const struct sockaddr *addr, socklen_t len);
int     listen(int fd, int backlog);
int     accept(int fd, struct sockaddr *addr, socklen_t *len);
int     accept4(int fd, struct sockaddr *addr, socklen_t *len, int flags);
int     connect(int fd, const struct sockaddr *addr, socklen_t len);
ssize_t send(int fd, const void *buf, size_t len, int flags);
ssize_t sendto(int fd, const void *buf, size_t len, int flags,
               const struct sockaddr *to, socklen_t tolen);
ssize_t sendmsg(int fd, const struct msghdr *msg, int flags);
ssize_t recv(int fd, void *buf, size_t len, int flags);
ssize_t recvfrom(int fd, void *buf, size_t len, int flags,
                 struct sockaddr *from, socklen_t *fromlen);
ssize_t recvmsg(int fd, struct msghdr *msg, int flags);
int     shutdown(int fd, int how);
int     getsockname(int fd, struct sockaddr *addr, socklen_t *len);
int     getpeername(int fd, struct sockaddr *addr, socklen_t *len);
int     setsockopt(int fd, int level, int name, const void *value, socklen_t len);
int     getsockopt(int fd, int level, int name, void *value, socklen_t *len);
int     socketpair(int domain, int type, int protocol, int fds[2]);

#ifdef __cplusplus
}
#endif
