#pragma once

/*
 * net.h - talking to netd, the network server ("net").
 *
 * netd owns the network card (eth0) and does the protocols on top of it:
 * ARP, IPv4, ICMP, UDP, DHCP, DNS and TCP. Programs ask it by calls; any
 * user may.
 *
 *   NET_INFO     -> the interface: MAC, IPv4 address, netmask, router, DNS
 *                server, link, the DHCP lease, and the mode (NET_MODE_*:
 *                DHCP or a fixed address, from /etc/network). The address
 *                is 0 until DHCP has got one (a second or so after boot).
 *   NET_RELOAD   root only: read /etc/network again and use it now (a new
 *                fixed address, or DHCP asked anew). RAT_EINVAL: the file
 *                is not right, and nothing changed (netd's log says why).
 *   NET_PING     send one ICMP echo request to `ip` and wait for the echo
 *                reply, at most timeout_ms -> how long it took. The call
 *                returns when the answer comes (netd serves others meanwhile).
 *   NET_RESOLVE  a host name ("example.com", or "93.184.215.14") -> its IPv4
 *                address, by asking the DNS server. RAT_ENOENT: no such
 *                name; RAT_ETIMEOUT: no answer; RAT_EAGAIN: no address yet.
 *
 * Sockets. A TCP connection, a TCP listener or a UDP socket is a handle,
 * and belongs to the process that opened it: when the process ends, netd
 * closes what it left open. Calls that wait take timeout_ms (0 = forever)
 * and, with NET_NOWAIT in flags, do not wait at all (RAT_EAGAIN instead).
 * Ports below 1024 are for root only.
 *
 *   NET_TCP_CONNECT  to ip:port -> handle, local_port. Returns when the other
 *                    side has answered (RAT_ECONNREFUSED: nobody listens
 *                    there; RAT_ETIMEOUT: no answer within timeout_ms, 0 = 20 s).
 *   NET_TCP_SEND     `size` bytes from data[] (at most NET_DATA_MAX) -> len.
 *                    It takes them all, waiting while netd still holds a lot
 *                    the other side has not taken yet; with NET_NOWAIT it
 *                    takes what fits now (maybe fewer, or RAT_EAGAIN).
 *   NET_TCP_RECV     up to `size` bytes -> data[], len. Waits until some
 *                    arrive. len 0 means the other side has finished sending.
 *   NET_TCP_SHUTDOWN no more from us: netd sends a FIN after what is queued;
 *                    receiving goes on.
 *   NET_TCP_CLOSE    we are done: netd sends what is left, then ends the
 *                    connection. The handle is gone at once.
 *   NET_TCP_LISTEN   wait for connections to `port` (0: any free one) ->
 *                    handle, local_port. `size`: how many may wait to be
 *                    accepted (1..8). RAT_EADDRINUSE: someone listens there.
 *   NET_TCP_ACCEPT   the next connection to listener `handle` -> its handle,
 *                    and who it is from (ip, port). Waits for one.
 *
 *   NET_UDP_OPEN     a UDP socket on `port` (0: any free one) -> handle,
 *                    local_port.
 *   NET_UDP_SEND     one datagram of `size` bytes (at most NET_UDP_MAX) from
 *                    data[] to ip:port.
 *   NET_UDP_RECV     the next datagram -> data[] (cut to `size`), len, and
 *                    whom it came from (ip, port). Waits for one.
 *   NET_UDP_CLOSE
 *
 *   NET_POLL         which of `size` handles (data[]: struct net_poll) are
 *                    ready -> data[]: the same, with revents filled in;
 *                    status: how many are ready. Waits until one is (like
 *                    poll(), which is built on it).
 *
 * For diagnosis (netstat, arp, traceroute):
 *
 *   NET_STAT         -> data[]: struct net_counters, then `len` struct
 *                    net_sock_info: every socket, any process's.
 *   NET_ARP          -> data[]: `len` struct net_arp_entry, the ARP cache.
 *   NET_PING with `ttl` set: the echo request may cross only that many
 *                    routers. The one where it runs out answers "time
 *                    exceeded": the reply then has icmp_type 11 and `from`
 *                    is that router (icmp_type 3: "unreachable").
 *
 * IPv4 addresses are uint32_t in host order: 10.0.2.15 is
 * 10 << 24 | 0 << 16 | 2 << 8 | 15 (NET_IP(10, 0, 2, 15)).
 */

#include <stdint.h>

#define NET_NAME "net"

#define NET_IP(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))

enum net_op {
    NET_INFO = 1,
    NET_PING,
    NET_RESOLVE,
    NET_TCP_CONNECT,
    NET_TCP_SEND,
    NET_TCP_RECV,
    NET_TCP_CLOSE,
    NET_TCP_SHUTDOWN,
    NET_TCP_LISTEN,
    NET_TCP_ACCEPT,
    NET_UDP_OPEN,
    NET_UDP_SEND,
    NET_UDP_RECV,
    NET_UDP_CLOSE,
    NET_POLL,
    NET_STAT,
    NET_ARP,
    NET_RELOAD,
};

#define NET_MODE_DHCP   0       /* net_reply.mode: the address is lent by DHCP */
#define NET_MODE_STATIC 1       /* ... set by hand, in /etc/network */

#define NET_DATA_MAX 8192       /* bytes in one NET_TCP_SEND or NET_TCP_RECV */
#define NET_UDP_MAX  1472       /* data in one datagram: what fits one frame */
#define NET_POLL_MAX 64         /* handles in one NET_POLL */

#define NET_NOWAIT   1          /* net_request.flags: never wait */

/* NET_POLL: one handle, what to wait for, and what is so. The bits are
   poll()'s: in (data, a connection to accept, or the end), out (room to
   send), err (broken off), hup (both directions finished), nval (no such
   handle). */
#define NET_POLLIN   0x001
#define NET_POLLOUT  0x004
#define NET_POLLERR  0x008
#define NET_POLLHUP  0x010
#define NET_POLLNVAL 0x020
struct net_poll {
    uint32_t handle;
    uint16_t events, revents;
};

#define NET_HOST_MAX 128        /* a host name, with its terminating 0 */

#define NET_PING_MAX 1400       /* data bytes in one echo request (no fragmenting) */

struct net_request {
    uint32_t op;
    uint32_t ip;                /* NET_PING, NET_TCP_CONNECT, NET_UDP_SEND: whom */
    uint32_t size;              /* NET_PING: data bytes (0..NET_PING_MAX);
                                   _SEND: bytes in data[]; _RECV: the most
                                   bytes wanted; NET_TCP_LISTEN: the backlog;
                                   NET_POLL: entries in data[] */
    uint32_t timeout_ms;        /* NET_PING: 0 = 1000; others: 0 = forever */
    uint16_t seq;               /* NET_PING: put in the request, shown by ping */
    uint16_t port;              /* _CONNECT, _LISTEN, NET_UDP_OPEN, NET_UDP_SEND */
    uint32_t handle;            /* the socket the call is about */
    uint32_t flags;             /* NET_NOWAIT */
    uint8_t  ttl;               /* NET_PING: 0 = the usual 64 */
    uint8_t  pad[3];
    char     name[NET_HOST_MAX];    /* NET_RESOLVE */
    uint8_t  data[];            /* _SEND; NET_POLL */
};

struct net_reply {
    int64_t  status;            /* 0, or RAT_ETIMEOUT (no answer), RAT_EAGAIN
                                   (too many pings waiting), RAT_EINVAL ... */
    uint8_t  mac[6];            /* NET_INFO */
    uint8_t  link_up;
    uint8_t  mode;              /* NET_INFO: NET_MODE_DHCP or NET_MODE_STATIC */
    uint32_t ip, netmask, router;   /* NET_INFO (NET_RESOLVE: ip = the answer;
                                       _ACCEPT, NET_UDP_RECV: who) */
    uint32_t dns;               /* NET_INFO: the DNS server */
    uint32_t lease_s;           /* NET_INFO: the DHCP lease, seconds (0: none) */
    uint64_t rtt_ns;            /* NET_PING: from sending to the answer */
    uint32_t from;              /* NET_PING: who answered */
    uint8_t  ttl;               /* NET_PING: the answer's time to live */
    uint8_t  icmp_type;         /* NET_PING: 0 echo reply, 11 time exceeded, 3 unreachable */
    uint16_t local_port;        /* _CONNECT, _LISTEN, NET_UDP_OPEN: our port */
    uint32_t handle;            /* _CONNECT, _LISTEN, _ACCEPT, NET_UDP_OPEN */
    uint32_t len;               /* _SEND, _RECV: bytes */
    uint16_t port;              /* _ACCEPT, NET_UDP_RECV: their port (ip: their address) */
    uint8_t  icmp_code;         /* NET_PING: for unreachable: 0 net, 1 host, 3 port ... */
    uint8_t  pad3;
    uint32_t pad4;              /* data[] starts where the struct ends: see below */
    uint8_t  data[];            /* _RECV; NET_POLL */
};

#define NET_ICMP_ECHO_REPLY     0
#define NET_ICMP_UNREACHABLE    3
#define NET_ICMP_TIME_EXCEEDED  11

/* NET_STAT: netd's counters. Written once, as an "X macro": each X(name,
   text) becomes a field here, and netstat walks the same list to print
   each with its text -- the two cannot drift apart. */
#define NET_COUNTERS(X) \
    X(frames_in,    "frames received from the card") \
    X(frames_out,   "frames sent to the card") \
    X(arp_in,       "ARP packets received") \
    X(arp_out,      "ARP packets sent") \
    X(ip_in,        "IP packets received") \
    X(ip_out,       "IP packets sent") \
    X(ip_dropped,   "IP packets dropped (damaged, fragments, not ours)") \
    X(loopback,     "packets sent to ourselves") \
    X(icmp_in,      "ICMP messages received") \
    X(icmp_out,     "ICMP messages sent") \
    X(udp_in,       "UDP datagrams received") \
    X(udp_out,      "UDP datagrams sent") \
    X(udp_no_port,  "UDP datagrams to a port nobody has") \
    X(udp_dropped,  "UDP datagrams dropped (queue full)") \
    X(dns_queries,  "DNS questions sent") \
    X(tcp_in,       "TCP segments received") \
    X(tcp_out,      "TCP segments sent") \
    X(tcp_resent,   "TCP segments sent again") \
    X(tcp_bad,      "TCP segments damaged") \
    X(tcp_rst_in,   "TCP resets received") \
    X(tcp_rst_out,  "TCP resets sent") \
    X(tcp_active,   "TCP connections opened by us") \
    X(tcp_passive,  "TCP connections accepted")

struct net_counters {
#define NET_COUNTER_FIELD(name, text) uint64_t name;
    NET_COUNTERS(NET_COUNTER_FIELD)
#undef NET_COUNTER_FIELD
};

/* NET_STAT: one socket. */
struct net_sock_info {
    uint8_t  proto;             /* 6 TCP, 17 UDP */
    uint8_t  state;             /* TCP: an index into NET_TCP_STATE_NAMES */
    uint16_t lport;
    uint32_t lip;               /* 0: any address (a listener) */
    uint32_t rip;               /* 0: none */
    uint16_t rport;
    uint16_t pad;
    uint32_t owner;             /* the process; 0: netd itself (DHCP, DNS) */
    uint32_t sendq, recvq;      /* bytes not yet acknowledged / not yet read
                                   (UDP: datagrams waiting) */
};
#define NET_TCP_STATE_NAMES { "free", "SYN_SENT", "ESTABLISHED", "FIN_WAIT_1", "FIN_WAIT_2", \
    "CLOSE_WAIT", "CLOSING", "LAST_ACK", "TIME_WAIT", "CLOSED", "LISTEN", "SYN_RCVD" }
#define NET_STAT_SOCKS_MAX 48

/* NET_ARP: one cache entry. */
struct net_arp_entry {
    uint32_t ip;
    uint8_t  mac[6];
    uint8_t  state;             /* 1 asking, 2 known */
    uint8_t  tries;             /* asking: questions sent so far */
    uint32_t age_ms;            /* since the answer (known) or the last question */
    uint32_t queued;            /* bytes waiting for the answer */
};
#define NET_ARP_MAX 16

/* Both sides clear the header with sizeof and then send sizeof + len bytes:
   that is only right if no padding at the end overlaps data[]. */
_Static_assert(sizeof(struct net_request) == __builtin_offsetof(struct net_request, data),
               "net_request: padding before data[]");
_Static_assert(sizeof(struct net_reply) == __builtin_offsetof(struct net_reply, data),
               "net_reply: padding before data[]");
