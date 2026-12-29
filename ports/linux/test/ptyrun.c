/*
 * ptyrun.c - a person at a terminal, for the tests:
 *   ptyrun COLUMNSxROWS COMMAND ... < SCRIPT
 * Lines of the script: "wait TEXT" (up to 100 s), "type TEXT" (\n, \xNN),
 * "size CxR", "hup" (the window is closed), "end" (wait for its end).
 * What appears goes to stdout. Exit: the command's status, 99: a wait failed.
 */
#define _GNU_SOURCE
#include <poll.h>
#include <pty.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static char seen[1 << 20];
static size_t count, from;
static int fd, ended;

static void look(int ms)
{
    struct pollfd p = { fd, POLLIN, 0 };
    char b[4096];
    if (ended) { usleep((unsigned)ms * 1000); return; }
    if (poll(&p, 1, ms) <= 0) return;
    ssize_t n = read(fd, b, sizeof b);
    if (n <= 0) { ended = 1; return; }
    fwrite(b, 1, (size_t)n, stdout);
    fflush(stdout);
    if (count + (size_t)n > sizeof seen - 1) count = from = 0;
    memcpy(seen + count, b, (size_t)n);
    count += (size_t)n;
}

int main(int argc, char **argv)
{
    struct winsize w = { 0 };
    char line[1000];
    int status;
    if (argc < 3 || sscanf(argv[1], "%hux%hu", &w.ws_col, &w.ws_row) != 2) return 2;
    pid_t pid = forkpty(&fd, NULL, NULL, &w);
    if (pid == 0) { execv(argv[2], argv + 2); _exit(127); }
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\n")] = 0;
        char *arg = strchr(line, ' ') ? strchr(line, ' ') + 1 : line + strlen(line);
        if (!strncmp(line, "wait ", 5)) {
            time_t end = time(NULL) + 100;
            char *at;
            while (!(at = memmem(seen + from, count - from, arg, strlen(arg)))) {
                if (time(NULL) > end || ended) { printf("\nptyrun: \"%s\" never came\n", arg); kill(pid, SIGKILL); return 99; }
                look(100);
            }
            from = (size_t)(at - seen) + strlen(arg);
        } else if (!strncmp(line, "type ", 5)) {
            for (; *arg; arg++) {
                char c = *arg;
                if (c == '\\' && arg[1] == 'n') { c = '\r'; arg++; }
                else if (c == '\\' && arg[1] == 'x') { c = (char)strtol((char[]){ arg[2], arg[3], 0 }, NULL, 16); arg += 3; }
                if (write(fd, &c, 1) != 1) break;
            }
        } else if (!strncmp(line, "size ", 5)) {
            sscanf(arg, "%hux%hu", &w.ws_col, &w.ws_row);
            ioctl(fd, TIOCSWINSZ, &w);
        } else if (!strcmp(line, "hup")) { close(fd); ended = 1; }
        else if (!strcmp(line, "end")) while (!ended) look(100);
    }
    while (waitpid(pid, &status, 0) != pid) ;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}
