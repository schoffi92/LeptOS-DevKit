/*
 * netsound - sound over the network, between two LeptOS computers or with
 * other programs that speak RTP.
 *
 *   netsound send HOST       what programs play here goes to HOST too
 *   netsound receive HOST    what HOST sends is heard here
 *
 * README.md has the options. Both are nodes of the audio graph (devkit
 * docs/sound.md): the function libsound calls for every block only copies
 * samples, and the main thread talks to the network.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <semaphore.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include <lsound.h>

#include "filter.h"
#include "rtp.h"
#include "shared.h"
#include "stream.h"

static struct {
    int         port;
    double      delay;
    const char *from;                   /* the node to send from; NULL: the card's */
    const char *name;
    int         any, links, verbose;
    long        seconds;
} opt = { .port = RTP_PORT, .delay = 0.06, .from = "Programs", .links = 1 };

static volatile sig_atomic_t stop;
static void on_signal(int sig)
{
    (void)sig;
    stop = 1;
}

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + t.tv_nsec / 1e9;
}

static int over(double began)
{
    return stop || (opt.seconds && now() - began >= (double)opt.seconds);
}

/* ---- The node ------------------------------------------------------------ */

/* Two links, left and right, from one node to another. */
static int link_pair(uint32_t from, uint32_t to)
{
    if (!from || !to) {
        errno = ENOENT;
        return -1;
    }
    for (unsigned c = 0; c < 2; c++)
        if (lsound_link(from, c, to, c) < 0 && errno != EEXIST)
            return -1;
    return 0;
}

static lsound *node_open(int sending, lsound_process process, void *ud)
{
    static struct audio_graph g;
    const char *name = opt.name ? opt.name : sending ? "netsend" : "netreceive";
    lsound *l = lsound_open(name, sending ? 2 : 0, sending ? 0 : 2, 0, process, ud);
    if (!l) {
        if (errno == EPERM)
            fprintf(stderr, "netsound: you are not in the group audio (sudo usermod -s NAME)\n");
        else
            perror("netsound: no node in the audio graph");
        return NULL;
    }
    if (!opt.links)
        return l;
    int ok = lsound_graph(&g) == 0;
    if (ok && sending)
        ok = link_pair(opt.from ? lsound_find(&g, opt.from) : lsound_card(&g), lsound_id(l)) == 0;
    else if (ok)
        ok = link_pair(lsound_id(l), lsound_card(&g)) == 0;
    if (!ok)                            /* not the end: links can be made later */
        fprintf(stderr, "netsound: not linked to %s: %s (soundctl link, or Sound Links)\n",
                sending && opt.from ? opt.from : "the card", strerror(errno));
    return l;
}

/* The sound service has ended; a new one comes by itself. */
static lsound *node_again(lsound *l, int sending, lsound_process process, void *ud, double began)
{
    fprintf(stderr, "netsound: the sound service has ended; waiting for the next\n");
    lsound_close(l);
    for (l = NULL; !l && !over(began); ) {
        sleep(1);
        l = node_open(sending, process, ud);
    }
    return l;
}

/* ---- The network --------------------------------------------------------- */

static int look_up(const char *host, struct sockaddr_in *a)
{
    struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM }, *found;
    int e = getaddrinfo(host, NULL, &hints, &found);
    if (e) {
        fprintf(stderr, "netsound: %s: %s\n", host, gai_strerror(e));
        return -1;
    }
    memcpy(a, found->ai_addr, sizeof *a);
    a->sin_port = htons((uint16_t)opt.port);
    freeaddrinfo(found);
    return 0;
}

/* ---- Sending --------------------------------------------------------------- */

#define SEND_RING 16384u                /* frames */

static struct sender {
    float    ring[2][SEND_RING];
    int64_t  written;                   /* by process() */
    uint32_t rate;
    uint64_t next;                      /* the block that should come */
    sem_t    more;
} out;

static void send_process(const struct lsound_block *b, void *ud)
{
    struct sender *s = ud;
    int64_t w = s->written;
    /* Blocks that came too late are silent, not missing: time goes on. */
    uint64_t gap = s->next && b->frame > s->next ? b->frame - s->next : 0;
    if (gap < SEND_RING / 4)
        for (; gap; gap--, w++)
            s->ring[0][w % SEND_RING] = s->ring[1][w % SEND_RING] = 0;
    s->next = b->frame + b->frames;
    for (uint32_t i = 0; i < b->frames; i++, w++) {
        s->ring[0][w % SEND_RING] = b->in[0][i];
        s->ring[1][w % SEND_RING] = b->in[1][i];
    }
    STORE(s->rate, b->rate);
    STORE(s->written, w);
    sem_post(&s->more);
}

static uint32_t random32(void)
{
    uint32_t r;
    arc4random_buf(&r, sizeof r);
    return r;
}

static int do_send(const char *host)
{
    static struct filter filter;
    struct sockaddr_in to;
    if (look_up(host, &to) < 0)
        return 1;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        perror("netsound: socket");
        return 1;
    }
    sem_init(&out.more, 0, 0);
    lsound *l = node_open(1, send_process, &out);
    if (!l)
        return 1;
    printf("Sending to %s, port %d. Ctrl+C ends it.\n", inet_ntoa(to.sin_addr), opt.port);
    fflush(stdout);

    uint8_t packet[RTP_HEADER + RTP_FRAMES * 4];
    uint32_t source = random32(), stamp = random32(), rate = 0;
    uint16_t sequence = (uint16_t)random32();
    uint64_t sent = 0, failed = 0;
    int64_t at = 0;
    double part = 0, step = 1, began = now(), told = began;
    while (!over(began)) {
        struct timespec until;
        clock_gettime(CLOCK_REALTIME, &until);
        until.tv_nsec += 200000000;
        if (until.tv_nsec >= 1000000000) {
            until.tv_sec++;
            until.tv_nsec -= 1000000000;
        }
        sem_timedwait(&out.more, &until);
        if (lsound_lost(l)) {
            l = node_again(l, 1, send_process, &out, began);
            if (!l)
                break;
            continue;
        }
        int64_t written = LOAD(out.written);
        uint32_t r = LOAD(out.rate);
        if (!r)
            continue;
        if (r != rate) {                /* the first block, or another card */
            rate = r;
            step = rate / 48000.0;
            filter_init(&filter, rate, 48000);
            at = written;
            part = 0;
        }
        if (written - at > (int64_t)SEND_RING / 2) {    /* we were held up for long */
            stamp += (uint32_t)((double)(written - at) / step);
            at = written;
        }
        while (at + (int64_t)(RTP_FRAMES * step) + FILTER_HALF + 2 <= written) {
            rtp_header(packet, sequence++, stamp, source);
            for (int i = 0; i < RTP_FRAMES; i++) {
                float v[2];
                for (int c = 0; c < 2; c++)
                    v[c] = rate == 48000 ? out.ring[c][at % SEND_RING]
                         : filter_at(&filter, out.ring[c], SEND_RING - 1, at, (float)part);
                rtp_frame(packet + RTP_HEADER + 4 * i, v[0], v[1]);
                part += step;
                at += (int64_t)part;
                part -= (double)(int64_t)part;
            }
            stamp += RTP_FRAMES;
            if (sendto(fd, packet, sizeof packet, 0, (struct sockaddr *)&to, sizeof to) < 0)
                failed++;
            else
                sent++;
        }
        if (opt.verbose && now() - told >= 10) {
            told = now();
            printf("%.0f s: %llu packets sent, %llu failed\n", told - began,
                   (unsigned long long)sent, (unsigned long long)failed);
            fflush(stdout);
        }
    }
    if (l)
        lsound_close(l);
    close(fd);
    printf("%llu packets sent, %llu failed\n", (unsigned long long)sent, (unsigned long long)failed);
    return sent == 0;
}

/* ---- Receiving --------------------------------------------------------------- */

static struct stream in;

static void receive_process(const struct lsound_block *b, void *ud)
{
    stream_read(ud, b->out[0], b->out[1], b->frames, b->rate);
}

static void tell(const char *what, double seconds)
{
    printf("%s%.0f s: %.1f ms wait, speed %+.1f ppm, %llu frames lost, %u dropouts, %u jumps\n",
           what, seconds, in.stats.waiting * 1000, (in.stats.speed - 1) * 1e6,
           (unsigned long long)in.stats.lost, (unsigned)in.stats.dropouts,
           (unsigned)in.stats.jumps);
    fflush(stdout);
}

static int do_receive(const char *host)
{
    struct sockaddr_in from = { 0 }, here = { 0 }, who;
    if (host && look_up(host, &from) < 0)
        return 1;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    here.sin_family = AF_INET;
    here.sin_port = htons((uint16_t)opt.port);
    if (fd < 0 || bind(fd, (struct sockaddr *)&here, sizeof here) < 0) {
        fprintf(stderr, "netsound: port %d: %s\n", opt.port, strerror(errno));
        return 1;
    }
    stream_init(&in, opt.delay);
    lsound *l = node_open(0, receive_process, &in);
    if (!l)
        return 1;
    printf("Waiting for sound from %s on port %d. Ctrl+C ends it.\n",
           host ? inet_ntoa(from.sin_addr) : "anybody", opt.port);
    fflush(stdout);

    static uint8_t packet[2048];
    struct in_addr playing = { 0 };     /* one sender at a time */
    uint32_t source = 0;
    double began = now(), told = began, last = -10;
    uint64_t good = 0, refused = 0;
    while (!over(began)) {
        struct pollfd p = { .fd = fd, .events = POLLIN };
        if (poll(&p, 1, 200) > 0) {
            socklen_t len = sizeof who;
            ssize_t n = recvfrom(fd, packet, sizeof packet, 0, (struct sockaddr *)&who, &len);
            struct rtp r;
            double t = now();
            if (n <= 0) {
                /* nothing after all */
            } else if ((host && who.sin_addr.s_addr != from.sin_addr.s_addr) ||
                       rtp_parse(packet, (size_t)n, &r) < 0) {
                refused++;
            } else if (t - last < 2 &&
                       (who.sin_addr.s_addr != playing.s_addr || r.source != source)) {
                refused++;              /* while another one plays */
            } else {
                if (who.sin_addr.s_addr != playing.s_addr || r.source != source) {
                    playing = who.sin_addr;
                    source = r.source;
                    printf("Sound from %s, %u Hz\n", inet_ntoa(playing), (unsigned)r.rate);
                    fflush(stdout);
                }
                last = t;
                stream_put(&in, &r);
                good++;
            }
        }
        if (lsound_lost(l) && !(l = node_again(l, 0, receive_process, &in, began)))
            break;
        if (opt.verbose && now() - told >= 10) {
            told = now();
            tell("", told - began);
        }
    }
    if (l)
        lsound_close(l);
    close(fd);
    tell("In all ", now() - began);
    printf("%llu packets played, %llu refused\n", (unsigned long long)good, (unsigned long long)refused);
    return good == 0;
}

/* ---- The command ------------------------------------------------------------- */

static int usage(void)
{
    fprintf(stderr,
            "usage: netsound send [options] HOST\n"
            "       netsound receive [options] HOST | --any\n"
            "  --port N       the UDP port (%d)\n"
            "  --name NAME    the node's name in the audio graph\n"
            "  --no-links     leave the links to soundctl or Sound Links\n"
            "  --seconds N    stop after that\n"
            "  -v             tell every 10 s how it goes\n"
            "send:\n"
            "  --card         what is heard here, not only what programs play\n"
            "  --mic          the microphone\n"
            "receive:\n"
            "  --delay MS     sound to keep waiting, 20 to 300 (60)\n"
            "  --any          play whoever sends\n", RTP_PORT);
    return 2;
}

static int number(const char *s, long least, long most, long *v)
{
    char *end;
    *v = strtol(s, &end, 10);
    return *s && !*end && *v >= least && *v <= most;
}

int main(int argc, char **argv)
{
    const char *host = NULL;
    if (argc < 2 || (strcmp(argv[1], "send") && strcmp(argv[1], "receive")))
        return usage();
    int sending = !strcmp(argv[1], "send");
    for (int i = 2; i < argc; i++) {
        const char *a = argv[i], *value = i + 1 < argc ? argv[i + 1] : "";
        long v;
        if (!strcmp(a, "--port") && number(value, 1, 65535, &v)) {
            opt.port = (int)v;
            i++;
        } else if (!strcmp(a, "--seconds") && number(value, 1, 100000000, &v)) {
            opt.seconds = v;
            i++;
        } else if (!strcmp(a, "--delay") && !sending && number(value, 20, 300, &v)) {
            opt.delay = v / 1000.0;
            i++;
        } else if (!strcmp(a, "--name") && *value) {
            opt.name = value;
            i++;
        } else if (!strcmp(a, "--card") && sending) {
            opt.from = NULL;
        } else if (!strcmp(a, "--mic") && sending) {
            opt.from = "Microphone";
        } else if (!strcmp(a, "--any") && !sending) {
            opt.any = 1;
        } else if (!strcmp(a, "--no-links")) {
            opt.links = 0;
        } else if (!strcmp(a, "-v")) {
            opt.verbose = 1;
        } else if (*a != '-' && !host) {
            host = a;
        } else {
            return usage();
        }
    }
    if (!host == !opt.any)              /* one of the two */
        return usage();
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGHUP, on_signal);          /* its Terminal window was closed */
    return sending ? do_send(host) : do_receive(host);
}
