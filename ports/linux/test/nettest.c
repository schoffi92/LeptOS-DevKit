/*
 * nettest.c - both ends for the test of ../net.c: "nettest serve" is the
 * world at 192.0.2.1, "nettest client" runs in the guest.
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

enum { ECHO = 7001, SOURCE, SINK, UDP_ECHO, RESETS, SLOW, HOLD, LOCAL };
#define WORLD "192.0.2.1"

static struct sockaddr_in at(const char *ip, int port)
{
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port) };
    inet_pton(AF_INET, ip, &a.sin_addr);
    return a;
}
static unsigned char byte(uint32_t i) { return (unsigned char)(i * 2654435761u >> 24); }
static int write_all(int fd, const void *p, size_t n)
{
    for (const char *c = p; n;) { ssize_t k = write(fd, c, n); if (k <= 0) return -1; c += k; n -= (size_t)k; }
    return 0;
}

/* ---- The world ------------------------------------------------------------------- */

static void *serve_one(void *arg)
{
    int fd = (int)((intptr_t)arg & 0xFFFF), port = (int)((intptr_t)arg >> 16);
    unsigned char b[16384];
    ssize_t n;
    uint32_t i = 0, bad = 0;
    switch (port) {
    case ECHO: case LOCAL: case HOLD: while ((n = read(fd, b, sizeof b)) > 0) if (write_all(fd, b, (size_t)n) != 0) break; break;
    case SOURCE:
        if (read(fd, b, 4) != 4) break;
        memcpy(&bad, b, 4);
        while (i < bad) {
            size_t k = bad - i < sizeof b ? bad - i : sizeof b;
            for (size_t j = 0; j < k; j++) b[j] = byte(i + (uint32_t)j);
            if (write_all(fd, b, k) != 0) break;
            i += (uint32_t)k;
        }
        break;
    case SLOW: case SINK:       /* until its end, then says what came */
        while ((n = read(fd, b, port == SLOW ? 3000 : sizeof b)) > 0) {
            for (ssize_t j = 0; j < n; j++) bad += b[j] != byte(i++);
            if (port == SLOW) usleep(5000);
        }
        n = snprintf((char *)b, sizeof b, "%u bytes, %u bad", i, bad);
        write_all(fd, b, (size_t)n);
        break;
    case RESETS: {
        struct linger l = { 1, 0 };
        if (read(fd, b, 1) == 1) setsockopt(fd, SOL_SOCKET, SO_LINGER, &l, sizeof l);
    }
    }
    close(fd);
    return NULL;
}

static void *listener(void *arg)
{
    int port = (int)(intptr_t)arg, fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = at(port == LOCAL ? "127.0.0.1" : WORLD, port);
    if (bind(fd, (struct sockaddr *)&a, sizeof a) != 0 || listen(fd, 64) != 0) { perror("nettest: listen"); exit(1); }
    for (;;) {
        pthread_t t;
        int c = accept(fd, NULL, NULL);
        if (c >= 0 && pthread_create(&t, NULL, serve_one, (void *)((intptr_t)port << 16 | c)) == 0) pthread_detach(t);
    }
    return NULL;
}

static void *udp(void *arg)             /* an echo, and a DNS server for which all names are WORLD */
{
    int port = (int)(intptr_t)arg, fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in a = at(WORLD, port), from;
    unsigned char b[2000];
    if (bind(fd, (struct sockaddr *)&a, sizeof a) != 0) { perror("nettest: udp"); exit(1); }
    for (;;) {
        socklen_t l = sizeof from;
        ssize_t n = recvfrom(fd, b, sizeof b, 0, (struct sockaddr *)&from, &l);
        if (n < 0) continue;
        if (port == 53) {
            int end = 12;
            while (end < n && b[end]) end += b[end] + 1;
            end += 5;
            b[2] = 0x81; b[3] = 0x80; b[8] = b[9] = b[10] = b[11] = 0; b[7] = b[end - 3] == 1;
            static const unsigned char answer[] = { 0xC0, 12, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 192, 0, 2, 1 };
            if (b[7]) memcpy(b + end, answer, 16);
            n = end + (b[7] ? 16 : 0);
        }
        sendto(fd, b, (size_t)n, 0, (struct sockaddr *)&from, l);
    }
    return NULL;
}

/* ---- The guest --------------------------------------------------------------------- */

static void is(const char *what, int ok)
{
    printf("%s: in Linux: %s%s%s\n", ok ? "PASS" : "FAIL", what, ok ? "" : ": ", ok ? "" : strerror(errno));
    fflush(stdout);
}
static int reach(const char *ip, int port)
{
    struct sockaddr_in a = at(ip, port);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0) return fd;
    int e = errno;
    close(fd);
    errno = e;
    return -1;
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }

static int echo(int fd, unsigned seed, size_t n)
{
    char *b = malloc(n), *c = malloc(n);
    for (size_t i = 0; i < n; i++) b[i] = (char)byte((uint32_t)i + seed);
    int ok = write_all(fd, b, n) == 0;
    for (size_t at_ = 0; ok && at_ < n;) { ssize_t k = read(fd, c + at_, n - at_); if (k <= 0) ok = 0; else at_ += (size_t)k; }
    ok = ok && !memcmp(b, c, n);
    free(b); free(c);
    return ok;
}

static int upload(int port, uint32_t size)
{
    static unsigned char b[60000];
    char said[100] = "", want[100];
    int fd = reach(WORLD, port);
    if (fd < 0) return 0;
    for (uint32_t i = 0; i < size;) {
        uint32_t k = size - i < sizeof b ? size - i : (uint32_t)sizeof b;
        for (uint32_t j = 0; j < k; j++) b[j] = byte(i + j);
        if (write_all(fd, b, k) != 0) return 0;
        i += k;
    }
    shutdown(fd, SHUT_WR);              /* and still hears the answer */
    size_t n = 0;
    ssize_t k;
    while ((k = read(fd, said + n, sizeof said - 1 - n)) > 0) n += (size_t)k;
    close(fd);
    snprintf(want, sizeof want, "%u bytes, 0 bad", size);
    if (strcmp(said, want)) printf("it said: %s\n", said);
    return !strcmp(said, want);
}

static void *one_of_many(void *arg)
{
    int fd = reach(WORLD, ECHO), ok = 0;
    if (fd >= 0) { ok = echo(fd, (unsigned)(intptr_t)arg, 20000); close(fd); }
    return (void *)(intptr_t)ok;
}

static void client(void)
{
    static unsigned char b[65536];
    int fd = reach(WORLD, ECHO), ok = 1;
    is("a connection", fd >= 0);
    is("an echo", echo(fd, 1, 5) && echo(fd, 2, 100000));
    close(fd);

    uint32_t size = 20000000, i = 0;
    ssize_t n;
    double t = now();
    fd = reach(WORLD, SOURCE);
    write_all(fd, &size, 4);
    while ((n = read(fd, b, sizeof b)) > 0) for (ssize_t j = 0; j < n; j++) ok &= b[j] == byte(i++);
    printf("(%u bytes in %.1f s)\n", i, now() - t);
    is("20 MB from there, whole", ok && i == size && n == 0);
    close(fd);

    /* One that reads slowly: our windows fill up and open again. */
    size = 1000000;
    i = 0;
    fd = reach(WORLD, SOURCE);
    write_all(fd, &size, 4);
    for (ok = 1; (n = read(fd, b, 9000)) > 0; usleep(3000)) for (ssize_t j = 0; j < n; j++) ok &= b[j] == byte(i++);
    is("1 MB, read slowly", ok && i == size);
    close(fd);
    t = now();
    ok = upload(SINK, 20000000);
    printf("(%.1f s)\n", now() - t);
    is("20 MB to there; the answer after our end", ok);
    is("to one that reads slowly", upload(SLOW, 1000000));

    errno = 0;
    is("nobody there: refused", reach(WORLD, 9) < 0 && errno == ECONNREFUSED);
    errno = 0;
    is("no such network", reach("240.0.0.1", 80) < 0 && errno == EHOSTUNREACH);
    fd = reach(WORLD, RESETS);
    n = write(fd, "x", 1);
    is("the other side breaks it off", n == 1 && read(fd, b, 1) < 0 && errno == ECONNRESET);
    close(fd);

    /* More at once than it has sockets for. */
    pthread_t many[30];
    void *r;
    for (int j = 0; j < 30; j++) pthread_create(&many[j], NULL, one_of_many, (void *)(intptr_t)(j * 1000));
    for (int j = ok = 0; j < 30; j++) { pthread_join(many[j], &r); ok += r != NULL; }
    is("30 at once", ok == 30);
    for (int j = ok = 0; j < 100; j++) { fd = reach(WORLD, ECHO); ok += fd >= 0 && echo(fd, 3, 10); close(fd); }
    is("100 one after another", ok == 100);

    struct sockaddr_in a = at(WORLD, UDP_ECHO), from;
    struct pollfd p = { socket(AF_INET, SOCK_DGRAM, 0), POLLIN, 0 };
    socklen_t l = sizeof from;
    for (int j = ok = 0; j < 20; j++) {
        size_t k = (size_t)(j * 77);
        memset(b, j, k);
        sendto(p.fd, b, k, 0, (struct sockaddr *)&a, sizeof a);
        if (poll(&p, 1, 3000) == 1 && recvfrom(p.fd, b, sizeof b, 0, (struct sockaddr *)&from, &l) == (ssize_t)k &&
            from.sin_addr.s_addr == a.sin_addr.s_addr && from.sin_port == a.sin_port) ok++;
    }
    is("UDP", ok == 20);
    is("LeptOS's own servers, as 100.115.92.1", (fd = reach("100.115.92.1", LOCAL)) >= 0 && echo(fd, 5, 1000));
    is("not as 127.0.0.1", reach("127.0.0.1", LOCAL) < 0);
    struct addrinfo *found = NULL, hints = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM };
    is("names", getaddrinfo("leptos.example", "80", &hints, &found) == 0 && found &&
                ((struct sockaddr_in *)found->ai_addr)->sin_addr.s_addr == a.sin_addr.s_addr);
    puts("end of it");
}

int main(int argc, char **argv)
{
    signal(SIGPIPE, SIG_IGN);
    if (argc == 2 && !strcmp(argv[1], "client")) { client(); return 0; }
    pthread_t t;
    for (int p = ECHO; p <= LOCAL; p++) pthread_create(&t, NULL, p == UDP_ECHO ? udp : listener, (void *)(intptr_t)p);
    pthread_create(&t, NULL, udp, (void *)(intptr_t)53);
    for (;;) pause();
}
