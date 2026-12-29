/*
 * ifaddrs.h - the network interfaces and their addresses (getifaddrs, as
 * on Linux and the BSDs). LeptOS has two: "lo" (127.0.0.1/8) and "eth0"
 * (netd's IPv4 address, netmask and broadcast address; listed once it has
 * an address). Games use it to find the LAN to look for servers on.
 */
#pragma once

#include <sys/socket.h>

#ifdef __cplusplus
extern "C" {
#endif

struct ifaddrs {
    struct ifaddrs *ifa_next;       /* the next one, NULL at the end */
    char *ifa_name;                 /* "lo", "eth0" */
    unsigned int ifa_flags;         /* IFF_* (<net/if.h>) */
    struct sockaddr *ifa_addr;      /* a struct sockaddr_in */
    struct sockaddr *ifa_netmask;
    union {
        struct sockaddr *ifu_broadaddr;     /* IFF_BROADCAST */
        struct sockaddr *ifu_dstaddr;       /* IFF_POINTOPOINT (never here) */
    } ifa_ifu;
    void *ifa_data;                 /* NULL */
};
#define ifa_broadaddr ifa_ifu.ifu_broadaddr
#define ifa_dstaddr   ifa_ifu.ifu_dstaddr

/* The list, in one allocation: give it back with freeifaddrs. 0, or -1
   with errno (ENOMEM; ENETDOWN: no netd). */
int getifaddrs(struct ifaddrs **list);
void freeifaddrs(struct ifaddrs *list);

#ifdef __cplusplus
}
#endif
