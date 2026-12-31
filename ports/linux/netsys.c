/* netsys.c: see net.h. On LeptOS netd is asked (<rat/net.h>); on Linux,
   for the tests, /etc/resolv.conf and a ping socket. */
#include <string.h>
#include <unistd.h>

#include "net.h"

#ifdef __LeptOS__
#include <rat/abi.h>
#include <rat/net.h>

static long call(long number, long a, long b)
{
    long r;
    __asm__ volatile("int $0x80" : "=a"(r) : "a"(number), "D"(a), "S"(b) : "rcx", "r11", "memory");
    return r;
}

static int ask(struct net_request *q, struct net_reply *a)
{
    long server = call(SYS_LOOKUP, (long)NET_NAME, 0);
    struct rat_call c = { (uintptr_t)q, sizeof *q, (uintptr_t)a, sizeof *a };
    if (server <= 0 || call(SYS_CALL, server, (long)&c) < 0) return -1;
    return a->status == 0 ? 0 : -1;
}

uint32_t sys_dns(void)
{
    struct net_request q = { .op = NET_INFO };
    struct net_reply a;
    memset(&a, 0, sizeof a);
    return ask(&q, &a) == 0 ? a.dns : 0;
}

int sys_ping(uint32_t ip, unsigned size, unsigned ms)
{
    struct net_request q = { .op = NET_PING, .ip = ip, .size = size < NET_PING_MAX ? size : NET_PING_MAX, .timeout_ms = ms };
    struct net_reply a;
    memset(&a, 0, sizeof a);
    return ask(&q, &a) == 0 && a.icmp_type == NET_ICMP_ECHO_REPLY ? 0 : -1;
}

#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <sys/socket.h>

uint32_t sys_dns(void)
{
    char line[200], ip[64];
    struct in_addr a = { 0 };
    FILE *f = fopen("/etc/resolv.conf", "r");
    while (f && !a.s_addr && fgets(line, sizeof line, f))
        if (sscanf(line, "nameserver %63s", ip) == 1) inet_pton(AF_INET, ip, &a);
    if (f) fclose(f);
    return ntohl(a.s_addr);
}

int sys_ping(uint32_t ip, unsigned size, unsigned ms)
{
    unsigned char b[1500] = { 8 };
    struct sockaddr_in to = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(ip) };
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_ICMP), r = -1;
    struct pollfd p = { fd, POLLIN, 0 };
    if (fd < 0) return -1;
    if (sendto(fd, b, 8 + (size < 1400 ? size : 1400), 0, (struct sockaddr *)&to, sizeof to) > 0 &&
        poll(&p, 1, (int)ms) == 1 && recv(fd, b, sizeof b, 0) >= 8 && b[0] == 0) r = 0;
    close(fd);
    return r;
}
#endif
