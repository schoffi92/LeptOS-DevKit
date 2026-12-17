#pragma once

/*
 * <netdb.h> - names to addresses. getaddrinfo asks netd's DNS resolver;
 * service names come from a small built-in table (there is no
 * /etc/services). IPv4 only.
 */

#include <netinet/in.h>

struct addrinfo {
    int              ai_flags;
    int              ai_family;
    int              ai_socktype;
    int              ai_protocol;
    socklen_t        ai_addrlen;
    struct sockaddr *ai_addr;
    char            *ai_canonname;
    struct addrinfo *ai_next;
};

#define AI_PASSIVE      0x0001          /* no host: any address, for bind */
#define AI_CANONNAME    0x0002
#define AI_NUMERICHOST  0x0004          /* never ask DNS */
#define AI_V4MAPPED     0x0008
#define AI_ALL          0x0010
#define AI_ADDRCONFIG   0x0020
#define AI_NUMERICSERV  0x0400

#define EAI_BADFLAGS    -1
#define EAI_NONAME      -2              /* no such host */
#define EAI_AGAIN       -3              /* the DNS server did not answer */
#define EAI_FAIL        -4
#define EAI_FAMILY      -6
#define EAI_SOCKTYPE    -7
#define EAI_SERVICE     -8
#define EAI_MEMORY      -10
#define EAI_SYSTEM      -11
#define EAI_OVERFLOW    -12

#define NI_MAXHOST      1025
#define NI_MAXSERV      32
#define NI_NUMERICHOST  1
#define NI_NUMERICSERV  2
#define NI_NOFQDN       4
#define NI_NAMEREQD     8
#define NI_DGRAM        16

struct hostent {
    char  *h_name;
    char **h_aliases;
    int    h_addrtype;
    int    h_length;
    char **h_addr_list;
};
#define h_addr h_addr_list[0]

struct servent {
    char  *s_name;
    char **s_aliases;
    int    s_port;                      /* network byte order */
    char  *s_proto;
};

#define HOST_NOT_FOUND  1
#define TRY_AGAIN       2
#define NO_RECOVERY     3
#define NO_DATA         4
#define NO_ADDRESS      NO_DATA

#ifdef __cplusplus
extern "C" {
#endif

extern int h_errno;

int         getaddrinfo(const char *node, const char *service, const struct addrinfo *hints,
                        struct addrinfo **res);
void        freeaddrinfo(struct addrinfo *res);
const char *gai_strerror(int error);
int         getnameinfo(const struct sockaddr *addr, socklen_t addrlen, char *host,
                        socklen_t hostlen, char *serv, socklen_t servlen, int flags);
struct hostent *gethostbyname(const char *name);
struct servent *getservbyname(const char *name, const char *proto);
const char *hstrerror(int error);

#ifdef __cplusplus
}
#endif
