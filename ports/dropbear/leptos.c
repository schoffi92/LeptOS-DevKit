/* leptos.c - what Dropbear calls and LeptOS's libc lacks, linked into each
 * program (build.sh passes it to configure in LIBS).
 *
 * gethostname: dropbearkey's "user@host" comment on a public key, and the
 *   client's known_hosts; uname()'s nodename.
 * initgroups: the server sets a user's groups before it runs the shell.
 *   LeptOS has no supplementary groups (getgroups returns none), so there
 *   is nothing to set: the primary group comes from setgid().
 * posix_stack_size: a LeptOS program starts on 16 KiB of stack without
 *   it; the key exchange and the big-number code want more. */

#include <errno.h>
#include <string.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <unistd.h>

#ifdef __LeptOS__
const size_t posix_stack_size = 1024 * 1024;
#endif

int gethostname(char *name, size_t len)
{
    struct utsname u;
    if (uname(&u) != 0)
        return -1;
    if (strlen(u.nodename) >= len) {
        errno = ENAMETOOLONG;
        return -1;
    }
    strcpy(name, u.nodename);
    return 0;
}

int initgroups(const char *user, gid_t group)
{
    (void)user;
    (void)group;
    return 0;
}
