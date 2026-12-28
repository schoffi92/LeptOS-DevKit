/* leptos.c - what xz calls and LeptOS's libc lacks, linked into it.
 *
 * dirname: <libgen.h> declares it.
 * posix_stack_size: a LeptOS program starts on 16 KiB of stack without it. */

#include <libgen.h>
#include <stddef.h>
#include <string.h>

const size_t posix_stack_size = 1024 * 1024;

/* POSIX's: "/usr/lib/" -> "/usr", "usr" -> ".", "/" -> "/". */
char *dirname(char *path)
{
    size_t n = path ? strlen(path) : 0;

    while (n > 1 && path[n - 1] == '/')         /* trailing slashes */
        n--;
    while (n > 0 && path[n - 1] != '/')         /* the last component */
        n--;
    if (n == 0)
        return (char *)".";
    while (n > 1 && path[n - 1] == '/')         /* the slashes before it */
        n--;
    path[n] = '\0';
    return path;
}
