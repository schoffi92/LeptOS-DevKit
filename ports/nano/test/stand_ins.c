/* stand_ins.c - leptos.c's functions, tried on this machine: basename and
 * dirname against POSIX's examples, getpwent on a passwd file of its own
 * (PASSWD_FILE: leptos.c is compiled with /etc/passwd replaced by it),
 * gethostname and ttyname_r. */

#include <errno.h>
#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

char *basename(char *);
char *dirname(char *);

static int fails;

static void same(const char *what, const char *got, const char *want)
{
    if (strcmp(got, want) == 0) {
        printf("PASS %s -> \"%s\"\n", what, got);
    } else {
        printf("FAIL %s -> \"%s\", want \"%s\"\n", what, got, want);
        fails++;
    }
}

static void base(const char *in, const char *want)
{
    char buf[64], what[80];
    strcpy(buf, in);
    snprintf(what, sizeof what, "basename(\"%s\")", in);
    same(what, basename(buf), want);
}

static void dir(const char *in, const char *want)
{
    char buf[64], what[80];
    strcpy(buf, in);
    snprintf(what, sizeof what, "dirname(\"%s\")", in);
    same(what, dirname(buf), want);
}

int main(void)
{
    struct passwd *pw;
    char host[256], tty[256];
    int n = 0, r;

    /* POSIX's tables (basename, dirname). */
    base("usr", "usr");       dir("usr", ".");
    base("usr/", "usr");      dir("usr/", ".");
    base("", ".");            dir("", ".");
    base("/", "/");           dir("/", "/");
    base("//", "/");          dir("//", "/");
    base("///", "/");         dir("///", "/");
    base("/usr/", "usr");     dir("/usr/", "/");
    base("/usr/lib", "lib");  dir("/usr/lib", "/usr");
    base("//usr//lib//", "lib"); dir("//usr//lib//", "//usr");
    base("/home//dwc//test", "test"); dir("/home//dwc//test", "/home//dwc");
    same("basename(NULL)", basename(NULL), ".");
    same("dirname(NULL)", dirname(NULL), ".");

    /* The passwd file of run_host_tests.sh: a comment, a blank line, 3 users. */
    setpwent();
    while ((pw = getpwent()) != NULL) {
        n++;
        if (n == 2) {
            same("getpwent #2 name", pw->pw_name, "jack");
            same("getpwent #2 dir", pw->pw_dir, "/home/jack");
            same("getpwent #2 shell", pw->pw_shell, "/bin/sh");
            if (pw->pw_uid != 1000 || pw->pw_gid != 100) {
                printf("FAIL getpwent #2 uid/gid %d/%d\n", (int)pw->pw_uid, (int)pw->pw_gid);
                fails++;
            }
        }
        if (n == 3)
            same("getpwent #3 (no shell field)", pw->pw_shell, "");
    }
    endpwent();
    printf("%s getpwent: %d entries\n", n == 3 ? "PASS" : "FAIL", n);
    fails += n != 3;
    setpwent();                                 /* closed: opens again */
    pw = getpwent();
    same("getpwent after endpwent", pw ? pw->pw_name : "(none)", "root");
    endpwent();

    r = gethostname(host, sizeof host);
    printf("%s gethostname: %d \"%s\"\n", r == 0 && host[0] ? "PASS" : "FAIL", r, host);
    fails += !(r == 0 && host[0]);
    r = gethostname(host, 1);
    printf("%s gethostname, no room: %d errno %d\n", r == -1 && errno == ENAMETOOLONG ? "PASS" : "FAIL", r, errno);
    fails += !(r == -1 && errno == ENAMETOOLONG);

    r = ttyname_r(-1, tty, sizeof tty);
    printf("%s ttyname_r(-1): %d\n", r != 0 ? "PASS" : "FAIL", r);
    fails += r == 0;
    if (isatty(0)) {
        r = ttyname_r(0, tty, 2);
        printf("%s ttyname_r, no room: %d\n", r == ERANGE ? "PASS" : "FAIL", r);
        fails += r != ERANGE;
    }

    printf("%d failed\n", fails);
    return fails;
}
