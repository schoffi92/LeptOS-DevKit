/*
 * netconf.h - /etc/network: how eth0 gets its address.
 *
 *   mode=dhcp       from the network's DHCP server (the usual)
 *   mode=static     the address below, set by hand
 *   address=10.0.2.15/24    static: the address and the network's size
 *                           (a prefix, /24, or a netmask, /255.255.255.0)
 *   router=10.0.2.2         static: where everything off our network goes
 *   dns=10.0.2.3            the DNS server. Static: needed for names.
 *                           DHCP: optional, used instead of the server's.
 *
 * Lines starting with # are comments. netd reads the file at start and
 * when root asks it to (NET_RELOAD: netcfg, the Network window).
 *
 * Only text in, text out here: netd (native), netcfg and netset (POSIX)
 * share it, and each reads and writes the file its own way.
 */
#ifndef NETCONF_H
#define NETCONF_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NETCONF_PATH "/etc/network"

#define NETCONF_DHCP   0
#define NETCONF_STATIC 1

struct netconf {
    int mode;                           /* NETCONF_DHCP or NETCONF_STATIC */
    uint32_t ip, netmask, router, dns;  /* host order; 0: not given */
};

/* The file's text -> *c. 0, or -1 with *why (English; mark it with
   _() to show it: the texts are N_()-marked) and *line (1-based, 0 when
   the problem is not one line's). A good file is also netconf_check'ed. */
int netconf_parse(const char *text, struct netconf *c, const char **why, int *line);

/* A whole setting makes sense: a static one has an address, a netmask
   whose ones come first, and a router on its own network. 0, or -1 with
   *why. */
int netconf_check(const struct netconf *c, const char **why);

/* "10.0.2.15" -> *ip. 0, or -1. */
int netconf_ip(const char *s, uint32_t *ip);
/* "10.0.2.15/24" or "10.0.2.15/255.255.255.0" -> *ip, *netmask. A bare
   address takes /24. 0, or -1. */
int netconf_cidr(const char *s, uint32_t *ip, uint32_t *netmask);
/* 255.255.255.0 -> 24; -1 if the ones do not all come first. */
int netconf_prefix(uint32_t netmask);

/* ip -> "10.0.2.15" (out: at least 16 bytes). */
void netconf_ip_text(uint32_t ip, char *out);

/* *c -> the file's text, with comments that explain it. The length, or
   -1 if cap is too small. */
int netconf_format(const struct netconf *c, char *out, size_t cap);


#ifdef __cplusplus
}
#endif
#endif
