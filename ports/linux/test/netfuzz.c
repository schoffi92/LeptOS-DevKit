/*
 * netfuzz.c - ../net.c against a guest that sends nonsense: packets that are
 * nearly right. netfuzz SEED SECONDS. Build it with the address and with the
 * thread sanitizer. It moves to a network namespace of its own first, which
 * has only "lo", or ends: nothing may get out.
 */
#define _GNU_SOURCE
#include <net/if.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <time.h>
#include "../net.c"

static uint8_t message[70000], room[NET_HEAD + 14 + 65535];
static size_t message_size;
static int waiting, rooms = 1;
static unsigned long answers;
/* What the port's side said last, per guest port: to send what fits. */
static struct { uint32_t number, expected; } last[8];

uint64_t now_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec; }
int queue_take(struct device *d, int q, struct request *r) { (void)d; (void)r; return q == TX ? (waiting ? waiting-- : 0) : rooms; }
void queue_done(struct device *d, int q, const struct request *r, uint32_t n)
{
    (void)d; (void)r;
    if (q != RX || !n) return;
    answers++;
    const uint8_t *p = room + IP_AT, *t = p + 20;
    if (get2(room + NET_HEAD + 12) != 0x0800) return;
    if (get2(p + 2) + 14u + NET_HEAD != n || fold(add_up(p, 20, 0)) != 0xFFFF) { printf("FAIL: a bad packet\n"); exit(1); }
    if (p[9] == 6) {
        uint32_t size = get2(p + 2) - 20u - (uint32_t)(t[12] >> 4) * 4;
        last[get2(t + 2) & 7].expected = get4(t + 4) + size + ((t[13] & 3) != 0);
        last[get2(t + 2) & 7].number = get4(t + 8);
    }
}
void device_interrupt(struct device *d) { (void)d; }
size_t request_in_size(const struct request *r) { (void)r; return sizeof room; }
size_t request_read(const struct request *r, size_t s, void *to, size_t n) { (void)r; (void)s; if (n > message_size) n = message_size; memcpy(to, message, n); return n; }
size_t request_write(const struct request *r, size_t s, const void *from, size_t n) { (void)r; (void)s; memcpy(room, from, n); return n; }

int host_windows(void) { return 1; }

static int port;
static void *echo(void *arg)
{
    int fd = (int)(intptr_t)arg;
    char b[5000];
    ssize_t n;
    while ((n = read(fd, b, sizeof b)) > 0) if (write(fd, b, (size_t)n) < 0) break;
    close(fd);
    return NULL;
}
static void *server(void *arg)
{
    int fd = (int)(intptr_t)arg;
    for (;;) { int c = accept(fd, NULL, NULL); if (c >= 0) start_thread(echo, (void *)(intptr_t)c); }
    return NULL;
}

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    signal(SIGPIPE, SIG_IGN);              /* as the program does */
    srand((unsigned)atoi(argv[1]));
    if (unshare(CLONE_NEWUSER | CLONE_NEWNET) != 0) { perror("netfuzz: its own network"); return 2; }
    struct ifreq q = { .ifr_name = "lo", .ifr_flags = IFF_UP };
    int s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = address(LOOPBACK, 0);
    socklen_t l = sizeof a;
    if (ioctl(s, SIOCSIFFLAGS, &q) != 0 || bind(s, (struct sockaddr *)&a, sizeof a) != 0 || listen(s, 50) != 0 || getsockname(s, (struct sockaddr *)&a, &l) != 0) { perror("netfuzz: lo"); return 2; }
    port = ntohs(a.sin_port);
    start_thread(server, (void *)(intptr_t)s);
    struct device *d = net_device();
    if (!d) return 2;
    pthread_mutex_init(&d->lock, NULL);
    d->accepted = d->features;
    unsigned long sent = 0, opened = 0;
    time_t end = time(NULL) + atoi(argv[2]);
    while (time(NULL) < end) {
        for (int i = 0; i < 200; i++, sent++) {
            pthread_mutex_lock(&d->lock);
            uint8_t *e = message + NET_HEAD, *p = e + 14, *t = p + 20;
            memset(message, 0, 100);
            size_t data = (size_t)(rand() % (rand() % 9 ? 3000 : 65000));
            int g = rand() % 8, kind = rand() % 20;
            put2(e + 12, kind == 0 ? 0x0806 : 0x0800);
            p[0] = 0x45;
            p[9] = (uint8_t)(kind < 15 ? 6 : kind < 18 ? 17 : 1);
            put4(p + 12, GUEST);
            put4(p + 16, rand() % 9 ? ROUTER : (uint32_t)rand());
            put2(t, 3000 + (uint32_t)g);
            put2(t + 2, rand() % 9 ? (uint32_t)port : (uint32_t)rand() % 65536);
            if (p[9] == 6) {
                static const uint8_t flags[] = { SYN, ACK, ACK, ACK, ACK | PSH, ACK | PSH, ACK | FIN, RST, SYN | ACK };
                t[12] = (uint8_t)(rand() % 9 ? 0x50 : rand());
                t[13] = rand() % 30 ? flags[rand() % (rand() % 5 ? 6 : 9)] : (uint8_t)rand();
                put4(t + 4, last[g].number + (rand() % 5 ? 0 : (uint32_t)(rand() % 4000 - 2000)));
                put4(t + 8, last[g].expected - (rand() % 3 ? 0 : (uint32_t)(rand() % 3000)));
                put2(t + 14, (uint32_t)rand() % 65536);
                for (int j = 20; j < 60; j++) t[j] = (uint8_t)(rand() % 5);
                data += 20;
            } else { put2(t + 4, rand() % 9 ? (uint32_t)data + 8 : (uint32_t)rand()); if (p[9] == 1) t[0] = 8; data += 8; }
            put2(p + 2, rand() % 30 ? (uint32_t)(20 + data) : (uint32_t)rand() % 65536);
            message_size = NET_HEAD + 34 + data;
            if (rand() % 20 == 0) message_size = (size_t)rand() % message_size;
            waiting = 1;
            rooms = rand() % 20 != 0;
            d->work(d);
            int n = 0;
            for (int j = 0; j < TCP_MAX; j++) {
                n += tcps[j].state == OPEN;
                if (tcps[j].in.used > RING || tcps[j].out.used > RING || tcps[j].in.at >= RING || tcps[j].out.at >= RING) { printf("FAIL: a ring\n"); return 1; }
            }
            opened += n > 0;
            if (rand() % 20000 == 0) d->reset(d);
            pthread_mutex_unlock(&d->lock);
        }
        usleep(1000);
    }
    pthread_mutex_lock(&d->lock);
    printf("PASS: network, seed %s: %lu packets, %lu answers, connections open for %lu\n", argv[1], sent, answers, opened);
    fflush(stdout);
    _exit(0);
}
