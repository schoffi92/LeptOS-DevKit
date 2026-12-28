/* sys/un.h - LeptOS has no Unix-domain sockets. LibVNCServer names the
   address type; socket(AF_UNIX) fails, and it copes. */
#pragma once
#include <sys/socket.h>
struct sockaddr_un {
    sa_family_t sun_family;
    char sun_path[108];
};
