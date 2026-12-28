/*
 * vncpasswd - set the passwords of LeptOS's VNC server, vncd.
 *
 *   sudo /apps/vncd/bin/vncpasswd [file]       (default /etc/vncd/passwd)
 *
 * Asks for the password twice, then for one for viewers that may only watch
 * (Enter: none). From a pipe it reads the lines without asking: the
 * password, and the view-only one if there is a second line.
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include "passwd.h"

#define PASSWD_MIN 6

/* A line without its newline, not shown while it is typed. 0, or -1. */
static int ask(const char *prompt, char *out, size_t size)
{
    struct termios old, quiet;
    int tty = isatty(0) && tcgetattr(0, &old) == 0;
    if (tty) {
        printf("%s", prompt);
        fflush(stdout);
        quiet = old;
        quiet.c_lflag &= ~ECHO;
        tcsetattr(0, TCSAFLUSH, &quiet);
    }
    char *got = fgets(out, size, stdin);
    if (tty) { tcsetattr(0, TCSAFLUSH, &old); printf("\n"); }
    if (!got) return -1;
    out[strcspn(out, "\r\n")] = '\0';
    return 0;
}

static int good(const char *p)
{
    if (strlen(p) < PASSWD_MIN) {
        fprintf(stderr, "vncpasswd: too short: at least %d characters\n", PASSWD_MIN);
        return 0;
    }
    for (const char *c = p; *c; c++)
        if (*c < 0x20 || *c > 0x7E) {
            fprintf(stderr, "vncpasswd: only ASCII characters: viewers disagree about others\n");
            return 0;
        }
    if (strlen(p) > PASSWD_MAX)
        fprintf(stderr, "vncpasswd: only the first %d characters count (a limit of VNC's)\n", PASSWD_MAX);
    return 1;
}

int main(int argc, char **argv)
{
    char full[256], view[256], again[256];
    const char *path = argc > 1 ? argv[1] : PASSWD_FILE;
    int tty = isatty(0);
    if (argc > 2 || path[0] == '-') {
        fprintf(stderr, "usage: vncpasswd [file]      (default %s)\n", PASSWD_FILE);
        return 2;
    }
    if (ask("Password: ", full, sizeof full) != 0 || !good(full)) return 1;
    if (tty && (ask("Again: ", again, sizeof again) != 0 || strcmp(full, again) != 0)) {
        fprintf(stderr, "vncpasswd: they differ; nothing was changed\n");
        return 1;
    }
    if (ask("Password for viewers that may only watch (Enter: none): ", view, sizeof view) != 0) view[0] = '\0';
    if (view[0]) {
        if (!good(view)) return 1;
        if (tty && (ask("Again: ", again, sizeof again) != 0 || strcmp(view, again) != 0)) {
            fprintf(stderr, "vncpasswd: they differ; nothing was changed\n");
            return 1;
        }
        if (strncmp(full, view, PASSWD_MAX) == 0) {
            fprintf(stderr, "vncpasswd: the two must differ (in the first %d characters)\n", PASSWD_MAX);
            return 1;
        }
    }
    if (passwd_save(path, full, view[0] ? view : NULL) != 0) {
        fprintf(stderr, "vncpasswd: %s: %s%s\n", path, strerror(errno),
                errno == EACCES || errno == EPERM ? " (use sudo)" : "");
        return 1;
    }
    printf("vncpasswd: written to %s\n", path);
    return 0;
}
