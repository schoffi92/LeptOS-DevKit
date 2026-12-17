#pragma once

/* <netinet/tcp.h> - TCP socket options. They are accepted and do nothing:
   netd sends what a program writes at once (there is no Nagle delay). */

#define TCP_NODELAY     1
#define TCP_MAXSEG      2
#define TCP_KEEPIDLE    4
#define TCP_KEEPINTVL   5
#define TCP_KEEPCNT     6
