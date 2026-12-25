/* leptos.c - what nano calls and LeptOS's libc lacks, linked into nano
 * (build.sh passes it to configure in LIBS, so configure finds them too).
 *
 * basename, dirname: <libgen.h> declares them, the libc has neither.
 * getpwent, setpwent, endpwent: ~user completion in the file browser and
 *   the Read File prompt; /etc/passwd read line by line.
 * gethostname: the host name written into a lock file; uname()'s nodename.
 * ttyname_r: gnulib's getlogin_r falls back on it; ttyname() copied.
 * posix_stack_size: a LeptOS program starts on 16 KiB of stack without
 *   it, too little for nano's regular expressions (syntax colouring). */

#include <errno.h>
#include <limits.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <unistd.h>

#ifdef __LeptOS__
const size_t posix_stack_size = 1024 * 1024;
#endif

/* POSIX's: "/usr/lib/" -> "lib", "/" -> "/", "" or NULL -> ".". */
char *basename(char *path)
{
    char *end, *start;
    if (path == NULL || *path == '\0')
        return (char *)".";
    end = path + strlen(path) - 1;
    while (end > path && *end == '/')
        *end-- = '\0';
    if (end == path && *end == '/')
        return path;
    start = strrchr(path, '/');
    return start ? start + 1 : path;
}

/* POSIX's: "/usr/lib/" -> "/usr", "usr" -> ".", "/" -> "/". */
char *dirname(char *path)
{
    char *end;
    if (path == NULL || *path == '\0')
        return (char *)".";
    end = path + strlen(path) - 1;
    while (end > path && *end == '/')           /* trailing slashes */
        end--;
    while (end >= path && *end != '/')          /* the last component */
        end--;
    if (end < path)
        return (char *)".";
    while (end > path && *end == '/')           /* the slashes before it */
        end--;
    end[1] = '\0';
    return path;
}

#ifndef PASSWD_FILE
#define PASSWD_FILE "/etc/passwd"     /* test/run_host_tests.sh sets its own */
#endif

static FILE *pwfile;
static struct passwd pwent;
static char pwline[1024];

void setpwent(void)
{
    if (pwfile)
        rewind(pwfile);
}

void endpwent(void)
{
    if (pwfile)
        fclose(pwfile);
    pwfile = NULL;
}

/* Splits at ':' in place; the field, or "" past the end. */
static char *field(char **p)
{
    char *start = *p, *colon;
    if (start == NULL)
        return (char *)"";
    colon = strchr(start, ':');
    if (colon) {
        *colon = '\0';
        *p = colon + 1;
    } else {
        *p = NULL;
    }
    return start;
}

struct passwd *getpwent(void)
{
    if (pwfile == NULL && (pwfile = fopen(PASSWD_FILE, "r")) == NULL)
        return NULL;
    while (fgets(pwline, sizeof pwline, pwfile)) {
        char *p = pwline;
        pwline[strcspn(pwline, "\r\n")] = '\0';
        if (pwline[0] == '\0' || pwline[0] == '#')
            continue;
        pwent.pw_name = field(&p);
        pwent.pw_passwd = field(&p);
        pwent.pw_uid = (uid_t)strtoul(field(&p), NULL, 10);
        pwent.pw_gid = (gid_t)strtoul(field(&p), NULL, 10);
        pwent.pw_gecos = field(&p);
#ifndef __GLIBC__                               /* newlib's field (LeptOS) */
        pwent.pw_comment = pwent.pw_gecos;
#endif
        pwent.pw_dir = field(&p);
        pwent.pw_shell = field(&p);
        return &pwent;
    }
    return NULL;
}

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

int ttyname_r(int fd, char *buf, size_t len)
{
    const char *name = ttyname(fd);
    if (name == NULL)
        return errno ? errno : ENOTTY;
    if (strlen(name) >= len)
        return ERANGE;
    strcpy(buf, name);
    return 0;
}
