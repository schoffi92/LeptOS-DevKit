/*
 * linux: a small Linux in a virtual machine, for the terminal.
 *
 *   linux                 a shell in it
 *   linux COMMAND ...     one command: its input, output and status are this one's
 *   linux --stop          end it, for all windows
 *   linux --reset         throw its disk away and begin anew
 *   -m MIB                its memory
 *   -v                    show what the kernel says as it starts
 *
 * The pack brings the kernel, the agent (guest/init.c) and a disk with
 * Alpine Linux, which is copied to the user's home the first time.
 *
 * The first `linux` starts another one in the background (--host), which has
 * the virtual machine; host.h says how they talk.
 */
#include <errno.h>
#include <fcntl.h>
#include <pwd.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <zlib.h>

#include "disk.h"
#include "files.h"
#include "guest.h"
#include "host.h"
#include "link.h"
#include "net.h"
#include "session.h"
#include "virtio.h"

const size_t posix_stack_size = 256 * 1024;

#ifndef FILES
#define FILES "/apps/linux/share/linux"
#endif

static const char *files = FILES;

static const char *in_pack(const char *name)
{
    size_t n = strlen(files) + strlen(name) + 2;
    char *p = malloc(n);
    if (!p) exit(125);
    snprintf(p, n, "%s/%s", files, name);
    return p;
}

/* ~/.local/share/linux, made. */
static const char *own_folder(void)
{
    static char p[1024];
    static const char *const part[] = { "/.local", "/share", "/linux" };
    const char *home = getenv("HOME");
    struct passwd *u;
    if ((!home || !*home) && (u = getpwuid(getuid()))) home = u->pw_dir;
    if (!home || strlen(home) > 900) return NULL;
    strcpy(p, home);
    for (int i = 0; i < 3; i++) {
        strcat(p, part[i]);
        mkdir(p, i < 2 ? 0755 : 0700);
    }
    return p;
}

/* The pack's disk, unpacked: beside its place first, so that half a one is never used. */
static int make_disk(const char *path)
{
    static char b[65536], temporary[1110];
    int n, fd;
    gzFile in = gzopen(in_pack("disk.gz"), "rb");
    snprintf(temporary, sizeof temporary, "%s.new", path);
    if (!in) { fprintf(stderr, "linux: %s: %s\n", in_pack("disk.gz"), strerror(errno)); return -1; }
    fprintf(stderr, "Setting up Linux in %s (only this once)...\n", path);
    fd = open(temporary, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    while (fd >= 0 && (n = gzread(in, b, sizeof b)) > 0)
        for (int at = 0; at < n;) {
            ssize_t k = write(fd, b + at, (size_t)(n - at));
            if (k <= 0) { n = -2; break; }
            at += (int)k;
        }
    int e = errno, bad = fd < 0 || n < 0 || !gzeof(in);
    gzclose(in);
    if (fd >= 0 && (fsync(fd) != 0 || close(fd) != 0) && !bad) { e = errno; bad = 1; }
    if (!bad && rename(temporary, path) != 0) { e = errno; bad = 1; }
    if (!bad) return 0;
    fprintf(stderr, "linux: cannot make %s: %s\n", path, n == -1 ? "the pack is damaged" : strerror(e));
    if (fd >= 0) unlink(temporary);
    return -1;
}

static int reset(const char *folder, const char *path)
{
    struct stat st;
    char answer[16];
    if (stat(path, &st) != 0) { fprintf(stderr, "linux: there is nothing to reset yet\n"); return 0; }
    if (host_runs(folder)) { fprintf(stderr, "linux: Linux is running: \"linux --stop\" ends it\n"); return 1; }
    fprintf(stderr, "This deletes your Linux with everything in it: programs, settings and files\n"
                    "(%s, %lld MB). Type yes to go on: ", path, (long long)(st.st_size >> 20));
    if (!fgets(answer, sizeof answer, stdin) || strcmp(answer, "yes\n")) { fprintf(stderr, "Nothing was changed.\n"); return 1; }
    if (unlink(path) != 0) { fprintf(stderr, "linux: %s: %s\n", path, strerror(errno)); return 1; }
    fprintf(stderr, "Done. The next start makes a new one.\n");
    return 0;
}

static int usage(int code)
{
    fprintf(code ? stderr : stdout,
            "usage: linux [-m MIB] [-v] [COMMAND ...]\n"
            "       linux --stop | --reset\n"
            "Without a command: a shell in Linux. What you change there is kept.\n"
            "Your LeptOS files are in " GUEST_FILES " there.\n");
    return code;
}

/* ---- In the background: the Linux itself ---------------------------------------------- */

#define BUSY 75                 /* exit status: another one was faster */

static int host(struct machine *m, const char *folder, const char *path)
{
    setsid();                   /* the window it was started from may close */
    if (chdir("/") != 0) return 125;
    int lock = host_lock(folder);
    if (lock == -1) return BUSY;
    if (machine_make(m) != 0) return 125;
    if (access(path, F_OK) != 0 && make_disk(path) != 0) return 125;
    struct disk *d = disk_open(path);
    if (!d && errno == EBUSY) return BUSY;
    if (!d) {
        fprintf(stderr, errno == EINVAL ? "linux: %s is damaged (linux --reset makes a new one)\n" : "linux: cannot open %s\n", path);
        return 125;
    }
    if (lock >= 0) close(lock);
    if (host_prepare(folder) != 0 || device_add(disk_device(d)) != 0 || device_add(link_device(host_received)) != 0 ||
        device_add(random_device()) != 0 || device_add(files_device(path)) != 0) {
        fprintf(stderr, "linux: cannot start its devices\n");
        return 125;
    }
    struct device *cable = net_device();
    if (!cable || device_add(cable) != 0) fprintf(stderr, "linux: LeptOS's network does not answer: Linux has none now\n");
    int r = machine_run();
    disk_flush(d);
    files_end();
    if (r == 0 && host_was_ready()) return 0;
    serial_last();
    fprintf(stderr, "linux: Linux stopped\n");
    return 125;
}

/* ---- In a window ------------------------------------------------------------------------- */

/* Starts the host and shows what it says until Linux is up. 0, or its exit status. */
static int start_host(char *self, unsigned mib)
{
    extern char **environ;
    char number[16], b[4096];
    char *words[10] = { self, "--host", "--files", (char *)files };
    int p[2], n = 4, status = 0;
    pid_t pid;
    posix_spawn_file_actions_t a;
    if (mib) { snprintf(number, sizeof number, "%u", mib); words[n++] = "-m"; words[n++] = number; }
    if (show_messages) words[n++] = "-v";
    if (pipe(p) != 0) return 125;
    posix_spawn_file_actions_init(&a);
    posix_spawn_file_actions_adddup2(&a, p[1], 2);
    posix_spawn_file_actions_addclose(&a, p[0]);
    posix_spawn_file_actions_addclose(&a, p[1]);
    posix_spawn_file_actions_addclose(&a, 0);           /* it needs its 32 descriptors */
    posix_spawn_file_actions_addclose(&a, 1);
    int e = posix_spawnp(&pid, self, &a, NULL, words, environ);
    posix_spawn_file_actions_destroy(&a);
    close(p[1]);
    if (e) {
        fprintf(stderr, "linux: cannot start %s: %s\n", self, strerror(e));
        close(p[0]);
        return 125;
    }
    ssize_t k;
    while ((k = read(p[0], b, sizeof b)) > 0 || (k < 0 && errno == EINTR))
        if (k > 0 && write(2, b, (size_t)k) < 0) break;
    close(p[0]);
    /* Up, or ended. */
    for (int i = 0; i < 20; i++) {
        if (waitpid(pid, &status, WNOHANG) == pid) return WIFEXITED(status) ? WEXITSTATUS(status) : 125;
        if (k == 0 && i > 1) break;
        usleep(50000);
    }
    return 0;
}

int main(int argc, char **argv)
{
    struct machine m = { 0 };
    enum { RUN, HOST, STOP, RESET } what = RUN;
    int i = 1;
    for (; i < argc && argv[i][0] == '-'; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--")) { i++; break; }
        if (!strcmp(a, "-v")) show_messages = 1;
        else if (!strcmp(a, "-m") && i + 1 < argc) m.mib = (unsigned)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(a, "--files") && i + 1 < argc) files = argv[++i];      /* for the tests */
        else if (!strcmp(a, "--host")) what = HOST;
        else if (!strcmp(a, "--stop")) what = STOP;
        else if (!strcmp(a, "--reset")) what = RESET;
        else return usage(!strcmp(a, "--help") || !strcmp(a, "-h") ? 0 : 2);
    }
    static char path[1100];
    const char *folder = own_folder();
    if (!folder) { fprintf(stderr, "linux: you have no home folder\n"); return 125; }
    snprintf(path, sizeof path, "%s/disk", folder);
    if (what == RESET) return reset(folder, path);
    m.kernel = in_pack("kernel");
    m.initrd = in_pack("initrd.gz");
    if (what == HOST) return host(&m, folder, path);

    signal(SIGPIPE, SIG_IGN);
    int started = 0;
    for (int tries = 0; tries < 600; tries++) {
        int fd = host_reach(folder);
        if (fd == -2) {
            fprintf(stderr, "linux: Linux still runs from before an update: \"linux --stop\", then try again\n");
            return 125;
        }
        if (what == STOP) {
            if (fd >= 0) { session_stop_linux(fd); usleep(200000); close(fd); }
            else if (!host_runs(folder)) return 0;
            usleep(100000);
            continue;
        }
        if (fd >= 0) {
            if (m.mib && !started) fprintf(stderr, "linux: Linux runs already: -m counts from its next start\n");
            int status = session_run(fd, argv + i);
            if (status >= 0) return status;
            fprintf(stderr, "linux: Linux stopped before the command had ended (%s/log may say why)\n", folder);
            return 125;
        }
        /* It is starting or ending just now, or there is none. */
        if (!host_runs(folder)) {
            int e = start_host(argv[0], m.mib);
            if (e && e != BUSY) return e;
            started = !e;
            if (started) continue;
        }
        usleep(100000);
    }
    fprintf(stderr, "linux: Linux does not answer\n");
    return 125;
}
