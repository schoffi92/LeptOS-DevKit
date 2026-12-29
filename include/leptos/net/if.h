/*
 * net/if.h - interface names and flags (POSIX: if_nametoindex and the
 * rest; the IFF_* flags getifaddrs reports). LeptOS's interfaces: 1 "lo",
 * 2 "eth0".
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#define IF_NAMESIZE 16

#define IFF_UP          0x1         /* it is up */
#define IFF_BROADCAST   0x2         /* it has a broadcast address */
#define IFF_LOOPBACK    0x8         /* the loopback interface */
#define IFF_POINTOPOINT 0x10
#define IFF_RUNNING     0x40        /* the link is up */
#define IFF_MULTICAST   0x1000      /* (never: no multicast) */

struct if_nameindex {
    unsigned int if_index;          /* 0 ends the list */
    char *if_name;
};

unsigned int if_nametoindex(const char *name);          /* 0: no such */
char *if_indextoname(unsigned int index, char *name);   /* NULL: no such (ENXIO) */
struct if_nameindex *if_nameindex(void);
void if_freenameindex(struct if_nameindex *list);

#ifdef __cplusplus
}
#endif
