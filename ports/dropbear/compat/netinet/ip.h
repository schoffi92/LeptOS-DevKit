/* netinet/ip.h - for Dropbear only (build.sh puts compat/ on the include
 * path). LeptOS has no such header; Dropbear includes it for IP_TOS, which
 * it sets only #ifdef IP_TOS. <netinet/in.h> is what LeptOS has.
 * IPPORT_RESERVED (BSD's, in <netdb.h> or <netinet/in.h> elsewhere): the
 * ports below it only root may forward from (svr-tcpfwd.c). */
#ifndef LEPTOS_COMPAT_NETINET_IP_H
#define LEPTOS_COMPAT_NETINET_IP_H
#include <netinet/in.h>
#ifndef IPPORT_RESERVED
#define IPPORT_RESERVED 1024
#endif
#endif
