/* leptos.c - what SQLite calls and LeptOS's libc lacks, built into
 * libsqlite3.a with -Dfchmod=sqlite_leptos_fchmod and the like (build.sh).
 *
 * fchmod, fchown: SQLite fixes the mode and owner of a new journal with
 * them and goes on if that fails; on LeptOS a new file gets its mode from
 * open() and the umask, and its owner is whoever made it.
 * gethostname: the shell's .prompt and the like; uname()'s nodename. */

#include <errno.h>
#include <string.h>
#include <sys/types.h>
#include <sys/utsname.h>

int sqlite_leptos_fchmod(int fd, mode_t mode)
{
    (void)fd;
    (void)mode;
    errno = ENOSYS;
    return -1;
}

int sqlite_leptos_fchown(int fd, uid_t owner, gid_t group)
{
    (void)fd;
    (void)owner;
    (void)group;
    errno = ENOSYS;
    return -1;
}

int sqlite_leptos_gethostname(char *name, size_t len)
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
