/*
 * net.h: the guest's network: a cable to a router (100.115.92.1) that this
 * program plays. What the guest sends is taken apart here, and this program
 * makes the connections itself, with ordinary sockets: outgoing only.
 */
#ifndef NET_H
#define NET_H

#include <stdint.h>

struct device *net_device(void);

/* netsys.c: what sockets do not give. Addresses as numbers, 1.2.3.4 = 0x01020304. */
uint32_t sys_dns(void);                                 /* the DNS server, or 0 */
int sys_ping(uint32_t ip, unsigned size, unsigned ms);  /* waits for the answer: 0, or -1 */

#endif
