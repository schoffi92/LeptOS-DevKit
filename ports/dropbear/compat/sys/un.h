/* sys/un.h - for Dropbear only (build.sh puts compat/ on the include path).
 *
 * LeptOS has no unix-domain sockets, nor this header. Dropbear includes it
 * everywhere and fills a sockaddr_un for agent and streamlocal forwarding,
 * which localoptions.h turns off: the type is enough for it to compile,
 * and socket(AF_UNIX, ...) fails at run time if anything still tries. */
#ifndef LEPTOS_COMPAT_SYS_UN_H
#define LEPTOS_COMPAT_SYS_UN_H

#include <sys/socket.h>

struct sockaddr_un {
    sa_family_t sun_family;     /* AF_UNIX */
    char sun_path[108];
};

#endif
