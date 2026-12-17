#pragma once

/* <arpa/inet.h> - IPv4 addresses as text ("10.0.2.15") and back. */

#include <netinet/in.h>

#ifdef __cplusplus
extern "C" {
#endif

in_addr_t   inet_addr(const char *text);            /* INADDR_NONE if it is not one */
int         inet_aton(const char *text, struct in_addr *out);   /* 1 = ok */
char       *inet_ntoa(struct in_addr addr);         /* a static buffer */
int         inet_pton(int family, const char *text, void *out); /* 1, 0 bad text, -1 family */
const char *inet_ntop(int family, const void *addr, char *out, socklen_t size);

#ifdef __cplusplus
}
#endif
