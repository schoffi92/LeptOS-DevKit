/*
 * net.c: see net.h.
 *
 * TCP ends here, on both sides: the guest's connection with this file, and
 * this program's own with the world. Between the two, a ring of bytes for
 * each direction. The cable to the guest loses nothing, so the TCP that is
 * played is simple; what the guest has not acknowledged is kept all the
 * same, and sent again when nothing is heard for a second.
 *
 * Threads: the device's takes what the guest sends (work); net_thread waits
 * for the sockets; connect() waits in LeptOS until the other side has
 * answered, so each connection is made in a thread of its own, and so is
 * each ping. All that is shared is under the device's lock.
 *
 * LeptOS gives a program 32 descriptors: here and in the windows (host.h)
 * SOCKETS of them. When all are in use, a new connection is not refused but
 * not answered: Linux asks again.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "guest.h"
#include "host.h"
#include "net.h"
#include "virtio.h"

#define IP(a, b, c, d) ((uint32_t)(a) << 24 | (b) << 16 | (c) << 8 | (d))
#define ROUTER   IP(100, 115, 92, 1)    /* also the DNS server; its other ports are LeptOS's own */
#define GUEST    IP(100, 115, 92, 2)
#define LOOPBACK IP(127, 0, 0, 1)

#ifndef TCP_MAX
#define TCP_MAX  13
#endif
#define UDP_MAX  3
#define PINGS_MAX 4
#define RING     131072u                /* a power of 2 */
#define SHIFT    2                      /* of our window */
#define MTU      1500u
#define BIG      61440u                 /* bytes in one piece, when the guest cuts it up itself */
#define STACK    (64 * 1024)

enum { RX, TX };
enum { F_CSUM = 1, F_GUEST_CSUM = 2, F_MAC = 1 << 5, F_GUEST_TSO4 = 1 << 7, F_HOST_TSO4 = 1 << 11, F_STATUS = 1 << 16 };
enum { FIN = 1, SYN = 2, RST = 4, PSH = 8, ACK = 16 };

struct ring { uint8_t *data; uint32_t at, used; };      /* at: the first byte */

struct tcp {
    enum { FREE, CONNECTING, DEAD, OPEN } state;        /* DEAD: given up, but connect() still waits */
    int fd;
    uint16_t guest_port, port;
    uint32_t ip;                        /* as the guest knows it */
    struct ring out, in;                /* to the world; to the guest: from `acked` on */
    uint32_t expected;                  /* from the guest: the next number */
    uint32_t acked, sent;               /* to the guest */
    uint32_t window;                    /* what it takes from `acked` on */
    uint32_t told;                      /* our window, as last told */
    uint32_t mss;
    uint8_t shift, answer;              /* its window's; it must hear from us */
    uint8_t end_in, end_sent, end_acked;        /* the world has finished; said to the guest; it knows */
    uint8_t end_out, end_passed;        /* the guest has finished; said to the world */
    uint8_t greeted;                    /* it has answered our SYN */
    uint8_t again;                      /* acknowledgements that said nothing new */
    uint64_t heard;                     /* the last time something moved, ns */
};
static struct tcp tcps[TCP_MAX];

struct udp { int fd; uint16_t guest_port; uint32_t to; uint64_t used; };        /* to: ROUTER, or 0: anybody */
static struct udp udps[UDP_MAX];

struct ping { int busy; uint32_t ip; unsigned size; uint8_t head[8], data[1480]; };
static struct ping pings[PINGS_MAX];

static struct device net;
static uint32_t dns;
static int bell = -1;                   /* a socket to itself: wakes net_thread */
static struct sockaddr_in bell_at;
static int ringing;
static uint8_t frame[10 + 14 + 65535];  /* for the guest */
static int injected;

#define NET_HEAD 10
#define IP_AT    (NET_HEAD + 14)
#define L4_AT    (IP_AT + 20)

static const uint8_t guest_mac[6] = { 0x52, 0x4C, 0x50, 0, 0, 2 }, our_mac[6] = { 0x52, 0x4C, 0x50, 0, 0, 1 };

static uint32_t get4(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint16_t get2(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static void put4(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static void put2(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }

static uint32_t add_up(const uint8_t *p, size_t n, uint32_t sum)
{
    for (; n > 1; p += 2, n -= 2) sum += get2(p);
    if (n) sum += (uint32_t)*p << 8;
    return sum;
}
static uint32_t fold(uint32_t s) { while (s >> 16) s = (s & 0xFFFF) + (s >> 16); return s; }

static struct sockaddr_in address(uint32_t ip, uint16_t port)
{
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(ip);
    a.sin_port = htons(port);
    return a;
}

static void ring_bell(void)
{
    if (ringing) return;
    ringing = 1;
    sendto(bell, "", 1, MSG_NOSIGNAL | MSG_DONTWAIT, (struct sockaddr *)&bell_at, sizeof bell_at);
}

/* ---- To the guest ------------------------------------------------------------------------- */

/* The frame, whose first `size` bytes after NET_HEAD are ready. Returns 0 if
   the guest has no room now. */
static int inject(size_t size)
{
    static struct request r;
    if (!queue_take(&net, RX, &r)) return 0;
    size_t n = request_in_size(&r) >= NET_HEAD + size ? request_write(&r, 0, frame, NET_HEAD + size) : 0;
    queue_done(&net, RX, &r, (uint32_t)n);
    injected = 1;
    return 1;
}

/* An IP packet with `size` bytes behind its 20. */
static int inject_ip(int protocol, uint32_t from, size_t size)
{
    static uint16_t number;
    uint8_t *e = frame + NET_HEAD, *p = frame + IP_AT;
    memcpy(e, guest_mac, 6);
    memcpy(e + 6, our_mac, 6);
    put2(e + 12, 0x0800);
    p[0] = 0x45; p[1] = 0;
    put2(p + 2, (uint32_t)(20 + size));
    put2(p + 4, ++number);
    put2(p + 6, 0x4000);
    p[8] = 64; p[9] = (uint8_t)protocol;
    put2(p + 10, 0);
    put4(p + 12, from);
    put4(p + 16, GUEST);
    put2(p + 10, ~fold(add_up(p, 20, 0)));
    return inject(14 + 20 + size);
}

/* The checksum of what is at L4_AT: with the addresses, for TCP and UDP. */
static uint32_t pseudo(int protocol, uint32_t from, size_t size)
{
    return (from >> 16) + (from & 0xFFFF) + (GUEST >> 16) + (GUEST & 0xFFFF) + (uint32_t)protocol + (uint32_t)size;
}

static uint32_t our_window(const struct tcp *c) { return (RING - c->out.used) >> SHIFT < 65535 ? (RING - c->out.used) >> SHIFT << SHIFT : 65535u << SHIFT; }

/* One piece to the guest: n bytes of c->in from the number `from` on. */
static int send_piece(struct tcp *c, int flags, uint32_t from, uint32_t n)
{
    uint8_t *t = frame + L4_AT;
    uint32_t head = flags & SYN ? 28 : 20;
    memset(frame, 0, NET_HEAD);
    put2(t, c->port);
    put2(t + 2, c->guest_port);
    put4(t + 4, from);
    put4(t + 8, flags & ACK ? c->expected : 0);
    t[12] = (uint8_t)(head / 4 << 4);
    t[13] = (uint8_t)flags;
    c->told = our_window(c);
    put2(t + 14, flags & SYN ? (c->told < 65535 ? c->told : 65535) : c->told >> SHIFT);
    put4(t + 16, 0);
    if (flags & SYN) {
        t[20] = 2; t[21] = 4; put2(t + 22, MTU - 40);
        t[24] = 1; t[25] = 3; t[26] = 3; t[27] = SHIFT;
    }
    if (n) {
        uint32_t at = (c->in.at + (from - c->acked)) % RING, k = RING - at < n ? RING - at : n;
        memcpy(t + head, c->in.data + at, k);
        memcpy(t + head + k, c->in.data, n - k);
    }
    uint32_t sum = fold(pseudo(6, c->ip, head + n));
    if (net.accepted & F_GUEST_CSUM) {                  /* the guest need not check it, or finishes it itself */
        put2(t + 16, sum);
        frame[0] = 1;
        uint16_t start = 14 + 20, offset = 16;
        memcpy(frame + 6, &start, 2);
        memcpy(frame + 8, &offset, 2);
        if (n > c->mss) {
            uint16_t size = (uint16_t)c->mss, all = 14 + 20 + 20;
            frame[1] = 1;
            memcpy(frame + 2, &all, 2);
            memcpy(frame + 4, &size, 2);
        }
    } else put2(t + 16, ~fold(add_up(t, head + n, sum)));
    if (!inject_ip(6, c->ip, head + n)) return 0;
    c->answer = 0;
    return 1;
}

static void send_reset(uint16_t port, uint16_t guest_port, uint32_t ip, uint32_t number, uint32_t ack)
{
    struct tcp c = { .port = port, .guest_port = guest_port, .ip = ip, .expected = ack, .out.used = RING };
    send_piece(&c, RST | ACK, number, 0);
}

/* What the guest may have now. */
static void pump(struct tcp *c)
{
    if (c->state != OPEN || !c->greeted) return;
    uint32_t most = net.accepted & F_GUEST_TSO4 && net.accepted & F_GUEST_CSUM ? BIG : c->mss;
    for (;;) {
        uint32_t gone = c->sent - c->acked;             /* on its way (and the end, if that was said) */
        if (c->end_sent) break;
        uint32_t n = c->in.used - gone, room = c->window > gone ? c->window - gone : 0;
        if (n > room) n = room;
        if (n > most) n = most;
        int end = c->end_in && gone + n == c->in.used;
        if (!n && !end) break;
        if (!send_piece(c, ACK | (n ? PSH : 0) | (end ? FIN : 0), c->sent, n)) break;
        if (!gone) c->heard = now_ns();
        c->sent += n + (uint32_t)end;
        c->end_sent = (uint8_t)end;
    }
    if (c->answer) send_piece(c, ACK, c->sent, 0);
}

/* "It cannot be reached": about a packet of the guest's to ip:port. */
static void unreachable(uint32_t ip, int code, int protocol, uint16_t guest_port, uint16_t port, uint32_t number)
{
    uint8_t *t = frame + L4_AT;
    memset(frame, 0, NET_HEAD);
    memset(t, 0, 36);
    t[0] = 3; t[1] = (uint8_t)code;
    t[8] = 0x45; put2(t + 10, 40); t[16] = 64; t[17] = (uint8_t)protocol;
    put4(t + 20, GUEST); put4(t + 24, ip);
    put2(t + 28, guest_port); put2(t + 30, port); put4(t + 32, number);
    put2(t + 2, ~fold(add_up(t, 36, 0)));
    inject_ip(1, ROUTER, 36);
}

/* ---- TCP ------------------------------------------------------------------------------------- */

static void release(struct tcp *c)
{
    if (c->fd >= 0) close(c->fd);
    free(c->in.data);
    free(c->out.data);
    memset(c, 0, sizeof *c);
    c->fd = -1;
    ring_bell();
}

static void give_up(struct tcp *c) { if (c->state == CONNECTING) c->state = DEAD; else if (c->state == OPEN) release(c); }

static void reset_both(struct tcp *c)   /* the world's side broke */
{
    send_reset(c->port, c->guest_port, c->ip, c->sent, c->expected);
    release(c);
}

/* Where the guest's address and port are really. 0: nowhere. */
static uint32_t real(uint32_t ip, uint16_t port)
{
    static uint64_t asked;
    if (ip == ROUTER && port == 53 && (!dns || now_ns() - asked > 10000000000ull)) {     /* (it may change) */
        dns = sys_dns();
        asked = now_ns();
    }
    if (ip == ROUTER) return port == 53 ? dns : LOOPBACK;
    if (ip >> 24 == 0 || ip >> 24 == 127 || ip >> 28 >= 14 || (ip ^ ROUTER) >> 8 == 0) return 0;
    return ip;
}

static void *connect_thread(void *arg)
{
    struct tcp *c = arg;
    pthread_mutex_lock(&net.lock);
    struct sockaddr_in to = address(real(c->ip, c->port), c->port);
    pthread_mutex_unlock(&net.lock);
    int fd = socket(AF_INET, SOCK_STREAM, 0), e = fd < 0 ? errno : 0, one = 1;
    if (fd >= 0 && connect(fd, (struct sockaddr *)&to, sizeof to) != 0) e = errno;
    if (!e) {
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    }
    pthread_mutex_lock(&net.lock);
    c->fd = fd;
    if (c->state == CONNECTING && !e) {
        c->state = OPEN;
        c->heard = now_ns();
        send_piece(c, SYN | ACK, c->acked - 1, 0);       /* (lost if there is no room: it asks again) */
        ring_bell();
    } else {
        if (c->state == CONNECTING) {
            if (e == ECONNREFUSED || e == ECONNRESET) send_reset(c->port, c->guest_port, c->ip, 0, c->expected);
            else unreachable(c->ip, 1, 6, c->guest_port, c->port, c->expected - 1);
        }
        release(c);
    }
    if (injected) { injected = 0; device_interrupt(&net); }
    pthread_mutex_unlock(&net.lock);
    return NULL;
}

static int start_thread(void *(*f)(void *), void *arg)
{
    pthread_t t;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, STACK);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    int e = pthread_create(&t, &a, f, arg);
    pthread_attr_destroy(&a);
    return e == 0 ? 0 : -1;
}

static void pass_out(struct tcp *c)     /* what the guest wrote, to the world */
{
    while (c->out.used) {
        uint32_t k = RING - c->out.at < c->out.used ? RING - c->out.at : c->out.used;
        ssize_t n = send(c->fd, c->out.data + c->out.at, k, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) { ring_bell(); break; }
        if (n <= 0) { reset_both(c); return; }
        c->out.at = (c->out.at + (uint32_t)n) % RING;
        c->out.used -= (uint32_t)n;
    }
    if (!c->out.used && c->end_out && !c->end_passed) {
        shutdown(c->fd, SHUT_WR);
        c->end_passed = 1;
    }
    /* It may have stopped for want of room. */
    if (c->told < RING / 4 && our_window(c) >= RING / 2) c->answer = 1;
}

static void pass_in(struct tcp *c)      /* what the world wrote, for the guest */
{
    while (!c->end_in && c->in.used < RING) {
        uint32_t at = (c->in.at + c->in.used) % RING, k = at < c->in.at ? c->in.at - at : RING - at;
        ssize_t n = recv(c->fd, c->in.data + at, k, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
        if (n < 0) { reset_both(c); return; }
        if (n == 0) c->end_in = 1;
        c->heard = now_ns();
        c->in.used += (uint32_t)n;
    }
}

static void send_again(struct tcp *c)   /* from the first that it has not acknowledged */
{
    c->sent = c->acked;
    if (!c->end_acked) c->end_sent = 0;
}

static void finished(struct tcp *c) { if (c->state == OPEN && c->end_acked && c->end_passed) release(c); }

static void tcp_in(uint32_t ip, const uint8_t *t, size_t size)
{
    if (size < 20 || (size_t)(t[12] >> 4) * 4 < 20 || (size_t)(t[12] >> 4) * 4 > size) return;
    uint16_t guest_port = get2(t), port = get2(t + 2);
    uint32_t number = get4(t + 4), ack = get4(t + 8), window = get2(t + 14);
    int flags = t[13];
    size_t head = (size_t)(t[12] >> 4) * 4;
    const uint8_t *data = t + head;
    uint32_t n = (uint32_t)(size - head);
    struct tcp *c = NULL;
    for (int i = 0; i < TCP_MAX && !c; i++)
        if (tcps[i].state != FREE && tcps[i].state != DEAD && tcps[i].guest_port == guest_port && tcps[i].port == port && tcps[i].ip == ip) c = &tcps[i];

    if (flags & RST) { if (c) give_up(c); return; }
    if (flags & SYN) {
        if (flags & ACK) return;
        if (c && c->expected == number + 1) {           /* asked again */
            if (c->state == OPEN && !c->greeted) send_piece(c, SYN | ACK, c->acked - 1, 0);
            return;
        }
        if (c) give_up(c);
        uint32_t where = real(ip, port);
        if (!where) { unreachable(ip, 1, 6, guest_port, port, number); return; }
        c = NULL;
        int used = 1 + host_windows();                  /* (one is kept for the next window) */
        for (int i = 0; i < TCP_MAX; i++) if (tcps[i].state == FREE) c = &tcps[i]; else used++;
        if (!c || used >= SOCKETS) return;
        memset(c, 0, sizeof *c);
        c->fd = -1;
        c->in.data = malloc(RING);
        c->out.data = malloc(RING);
        c->guest_port = guest_port;
        c->port = port;
        c->ip = ip;
        c->expected = number + 1;
        c->mss = 536;
        c->window = window;
        for (size_t i = 20; i < head && t[i];) {
            if (t[i] == 1) { i++; continue; }
            if (i + 1 >= head || t[i + 1] < 2 || i + t[i + 1] > head) break;
            if (t[i] == 2 && t[i + 1] == 4) c->mss = get2(t + i + 2);
            if (t[i] == 3 && t[i + 1] == 3) c->shift = t[i + 2] < 14 ? t[i + 2] : 14;
            i += t[i + 1];
        }
        if (c->mss < 64) c->mss = 64;
        if (c->mss > MTU - 40) c->mss = MTU - 40;
        if (getentropy(&c->acked, sizeof c->acked) != 0) c->acked = (uint32_t)now_ns();
        c->sent = c->acked;
        c->state = CONNECTING;
        if (!c->in.data || !c->out.data || start_thread(connect_thread, c) != 0) release(c);
        return;
    }
    if (!c || c->state != OPEN) {
        if (!c) send_reset(port, guest_port, ip, flags & ACK ? ack : 0, number + n + (flags & FIN ? 1 : 0));
        return;
    }
    if (!(flags & ACK)) return;

    c->greeted = 1;

    /* What it acknowledges. */
    uint32_t news = ack - c->acked, gone = c->sent - c->acked;
    window <<= c->shift;
    if (news && news <= gone) {
        uint32_t bytes = news < c->in.used ? news : c->in.used;
        c->in.at = (c->in.at + bytes) % RING;
        c->in.used -= bytes;
        c->acked = ack;
        if (news > bytes) c->end_acked = 1;
        c->heard = now_ns();
        c->again = 0;
        ring_bell();                                    /* (there is room again) */
    } else if (!news && gone && !n && !(flags & FIN) && window == c->window && ++c->again == 3) send_again(c);
    if (news <= gone) c->window = window;

    /* What it says. */
    if (!n && !(flags & FIN)) {
        if (number + 1 == c->expected) c->answer = 1;   /* "are you there?" */
        return;
    }
    c->answer = 1;
    uint32_t known = c->expected - number;              /* heard before */
    if (known > n || c->end_out) return;                /* (all of it; or something is missing) */
    data += known;
    n -= known;
    uint32_t k = n < RING - c->out.used ? n : RING - c->out.used, at = (c->out.at + c->out.used) % RING;
    uint32_t first = k < RING - at ? k : RING - at;
    memcpy(c->out.data + at, data, first);
    memcpy(c->out.data, data + first, k - first);
    c->out.used += k;
    c->expected += k;
    if (flags & FIN && k == n) {
        c->end_out = 1;
        c->expected++;
    }
    c->heard = now_ns();
    pass_out(c);
}

/* ---- UDP and ping ------------------------------------------------------------------------------- */

static void udp_in(uint32_t ip, const uint8_t *u, size_t size)
{
    if (size < 8 || get2(u + 4) < 8 || get2(u + 4) > size || size > MTU - 20) return;
    uint16_t guest_port = get2(u), port = get2(u + 2);
    uint32_t to = ip == ROUTER ? ROUTER : 0, where = real(ip, port);
    struct udp *f = NULL;
    if (!where) return;
    for (int i = 0; i < UDP_MAX; i++) if (udps[i].fd >= 0 && udps[i].guest_port == guest_port && udps[i].to == to) f = &udps[i];
    if (!f) {
        f = &udps[0];
        for (int i = 1; i < UDP_MAX && f->fd >= 0; i++) if (udps[i].fd < 0 || udps[i].used < f->used) f = &udps[i];
        if (f->fd >= 0) close(f->fd);
        f->fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (f->fd < 0) return;
        fcntl(f->fd, F_SETFL, fcntl(f->fd, F_GETFL, 0) | O_NONBLOCK);
        f->guest_port = guest_port;
        f->to = to;
        ring_bell();
    }
    f->used = now_ns();
    struct sockaddr_in a = address(where, port);
    sendto(f->fd, u + 8, (size_t)get2(u + 4) - 8, MSG_NOSIGNAL, (struct sockaddr *)&a, sizeof a);
    ring_bell();                /* (LeptOS gives it a port now: it can be waited for) */
}

static void udp_out(struct udp *f)
{
    for (int i = 0; i < 64; i++) {
        struct sockaddr_in a;
        socklen_t l = sizeof a;
        uint8_t *u = frame + L4_AT;
        ssize_t n = recvfrom(f->fd, u + 8, MTU - 28, 0, (struct sockaddr *)&a, &l);
        if (n < 0) return;
        memset(frame, 0, NET_HEAD);
        put2(u, ntohs(a.sin_port));
        put2(u + 2, f->guest_port);
        put2(u + 4, (uint32_t)n + 8);
        put2(u + 6, 0);
        f->used = now_ns();
        inject_ip(17, f->to ? f->to : ntohl(a.sin_addr.s_addr), (size_t)n + 8);
    }
}

static void pong(uint32_t ip, const uint8_t *head, const uint8_t *data, size_t size)
{
    uint8_t *t = frame + L4_AT;
    memset(frame, 0, NET_HEAD);
    memcpy(t, head, 8);
    memcpy(t + 8, data, size);
    t[0] = t[1] = 0;
    put2(t + 2, 0);
    put2(t + 2, ~fold(add_up(t, 8 + size, 0)));
    inject_ip(1, ip, 8 + size);
}

static void *ping_thread(void *arg)
{
    struct ping *p = arg;
    int r = sys_ping(p->ip, p->size, 4000);
    pthread_mutex_lock(&net.lock);
    if (r == 0) pong(p->ip, p->head, p->data, p->size);
    p->busy = 0;
    if (injected) { injected = 0; device_interrupt(&net); }
    pthread_mutex_unlock(&net.lock);
    return NULL;
}

static void icmp_in(uint32_t ip, const uint8_t *t, size_t size)
{
    if (size < 8 || size > MTU - 20 || t[0] != 8) return;
    if (ip == ROUTER) { pong(ip, t, t + 8, size - 8); return; }
    if (!real(ip, 0)) return;
    for (int i = 0; i < PINGS_MAX; i++) {
        struct ping *p = &pings[i];
        if (p->busy) continue;
        p->ip = ip;
        p->size = (unsigned)size - 8;
        memcpy(p->head, t, 8);
        memcpy(p->data, t + 8, size - 8);
        p->busy = start_thread(ping_thread, p) == 0;
        return;
    }
}

/* ---- From the guest ------------------------------------------------------------------------------- */

static void frame_in(const uint8_t *e, size_t size)
{
    if (size < 14) return;
    const uint8_t *p = e + 14;
    size -= 14;
    if (get2(e + 12) == 0x0806) {                       /* ARP: who has our address? */
        if (size < 28 || get2(p + 6) != 1 || get4(p + 24) != ROUTER) return;
        uint8_t *a = frame + NET_HEAD;
        memset(frame, 0, NET_HEAD);
        memcpy(a, guest_mac, 6);
        memcpy(a + 6, our_mac, 6);
        put2(a + 12, 0x0806);
        memcpy(a + 14, p, 6);
        put2(a + 20, 2);
        memcpy(a + 22, our_mac, 6);
        put4(a + 28, ROUTER);
        memcpy(a + 32, p + 8, 10);
        inject(42);
        return;
    }
    if (get2(e + 12) != 0x0800 || size < 20 || p[0] >> 4 != 4) return;
    size_t head = (size_t)(p[0] & 15) * 4, all = get2(p + 2);
    if (head < 20 || all < head || all > size || get4(p + 12) != GUEST || get2(p + 6) & 0x3FFF) return;
    uint32_t ip = get4(p + 16);
    switch (p[9]) {
    case 1: icmp_in(ip, p + head, all - head); break;
    case 6: tcp_in(ip, p + head, all - head); break;
    case 17: udp_in(ip, p + head, all - head); break;
    }
}

/* ---- The world: a thread that waits for the sockets --------------------------------------------------- */

static void *net_thread(void *unused)
{
    struct pollfd p[1 + TCP_MAX + UDP_MAX];
    int which[1 + TCP_MAX + UDP_MAX];
    for (;;) {
        int n = 1, wait = -1;
        pthread_mutex_lock(&net.lock);
        p[0] = (struct pollfd){ .fd = bell, .events = POLLIN };
        for (int i = 0; i < TCP_MAX; i++) {
            struct tcp *c = &tcps[i];
            if (c->state != OPEN) continue;
            short events = (short)((!c->end_in && c->in.used < RING ? POLLIN : 0) | (c->out.used ? POLLOUT : 0));
            if (c->sent != c->acked) wait = 250;
            else if (c->end_passed && wait < 0) wait = 10000;
            if (!events) continue;                      /* (it could only say "closed", again and again) */
            p[n] = (struct pollfd){ .fd = c->fd, .events = events };
            which[n++] = i;
        }
        for (int i = 0; i < UDP_MAX; i++) {
            struct udp *f = &udps[i];
            if (f->fd < 0) continue;
            if (now_ns() - f->used > 60000000000ull) { close(f->fd); f->fd = -1; continue; }
            if (wait < 0) wait = 10000;
            p[n] = (struct pollfd){ .fd = f->fd, .events = POLLIN };
            which[n++] = TCP_MAX + i;
        }
        pthread_mutex_unlock(&net.lock);

        if (poll(p, (nfds_t)n, wait) < 0) usleep(10000);        /* (one of them was closed meanwhile) */

        pthread_mutex_lock(&net.lock);
        if (p[0].revents) {
            char b[16];
            while (recv(bell, b, sizeof b, MSG_DONTWAIT) >= 0) ;
        }
        ringing = 0;
        for (int i = 1; i < n; i++) {
            if (!p[i].revents) continue;
            if (which[i] >= TCP_MAX) {
                struct udp *f = &udps[which[i] - TCP_MAX];
                if (f->fd == p[i].fd) udp_out(f);
                continue;
            }
            struct tcp *c = &tcps[which[i]];
            if (c->state != OPEN || c->fd != p[i].fd) continue;
            if (c->out.used) pass_out(c);
            if (c->state == OPEN) pass_in(c);
        }
        uint64_t now = now_ns();
        for (int i = 0; i < TCP_MAX; i++) {
            struct tcp *c = &tcps[i];
            if (c->state != OPEN) continue;
            if (c->sent != c->acked && now - c->heard > 1000000000ull) {
                c->heard = now;
                send_again(c);
            }
            /* The guest's program is long gone, the world does not finish. */
            if (c->end_passed && !c->end_in && now - c->heard > 120000000000ull) { reset_both(c); continue; }
            pump(c);
            finished(c);
        }
        if (injected) { injected = 0; device_interrupt(&net); }
        pthread_mutex_unlock(&net.lock);
    }
    return unused;
}

static void work(struct device *d)
{
    static struct request r;
    static uint8_t b[NET_HEAD + 14 + 65535];
    static int started;
    int any = 0;
    if (!started) started = start_thread(net_thread, NULL) == 0;
    while (queue_take(d, TX, &r)) {
        size_t n = request_read(&r, 0, b, sizeof b);
        queue_done(d, TX, &r, 0);
        any = 1;
        if (n > NET_HEAD) frame_in(b + NET_HEAD, n - NET_HEAD);
    }
    for (int i = 0; i < TCP_MAX; i++) {
        pump(&tcps[i]);
        finished(&tcps[i]);
    }
    if (any || injected) { injected = 0; device_interrupt(d); }
}

static void reset(struct device *d)
{
    (void)d;
    for (int i = 0; i < TCP_MAX; i++) give_up(&tcps[i]);
    for (int i = 0; i < UDP_MAX; i++) { if (udps[i].fd >= 0) close(udps[i].fd); udps[i].fd = -1; }
}

static struct __attribute__((packed)) { uint8_t mac[6]; uint16_t status; } registers;
static struct device net = {
    .name = "network", .virtio_id = 1, .class_code = 0x020000, .queues = 2, .work = work, .reset = reset,
    .features = F_CSUM | F_GUEST_CSUM | F_MAC | F_GUEST_TSO4 | F_HOST_TSO4 | F_STATUS,
    .config = &registers, .config_size = sizeof registers,
};

struct device *net_device(void)
{
    socklen_t l = sizeof bell_at;
    for (int i = 0; i < UDP_MAX; i++) udps[i].fd = -1;
    for (int i = 0; i < TCP_MAX; i++) tcps[i].fd = -1;
    memcpy(registers.mac, guest_mac, 6);
    registers.status = 1;                               /* the cable is in */
    bell_at = address(LOOPBACK, 0);
    bell = socket(AF_INET, SOCK_DGRAM, 0);
    if (bell < 0 || bind(bell, (struct sockaddr *)&bell_at, sizeof bell_at) != 0 ||
        getsockname(bell, (struct sockaddr *)&bell_at, &l) != 0) {
        if (bell >= 0) close(bell);
        return NULL;
    }
    return &net;
}
