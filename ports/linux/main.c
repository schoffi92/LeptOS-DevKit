/*
 * linux: a small Linux in a virtual machine, for the terminal.
 *
 *   linux                 a shell in it
 *   linux COMMAND ...     one command: its input, output and status are this one's
 *   linux --reset         throw its disk away and begin anew
 *   -m MIB                its memory
 *   -v                    show what the kernel says as it starts
 *
 * The pack brings the kernel, the agent (guest/init.c) and a disk with
 * Alpine Linux, which is copied to the user's home the first time.
 */
#include <errno.h>
#include <fcntl.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#include "disk.h"
#include "files.h"
#include "guest.h"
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

/* ~/.local/share/linux/disk, its folders made. */
static const char *disk_path(void)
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
    strcat(p, "/disk");
    return p;
}

/* The pack's disk, unpacked: beside its place first, so that half a one is never used. */
static int make_disk(const char *path)
{
    static char b[65536], temporary[1100];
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

static int reset(const char *path)
{
    struct stat st;
    char answer[16];
    if (stat(path, &st) != 0) { fprintf(stderr, "linux: there is nothing to reset yet\n"); return 0; }
    struct disk *d = disk_open(path);
    if (!d && errno == EBUSY) { fprintf(stderr, "linux: Linux is running: end it first\n"); return 1; }
    disk_close(d);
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
            "       linux --reset\n"
            "Without a command: a shell in Linux. What you change there is kept.\n"
            "Your LeptOS files are in " GUEST_FILES " there.\n");
    return code;
}

int main(int argc, char **argv)
{
    struct machine m = { 0 };
    int i = 1, begin_anew = 0;
    for (; i < argc && argv[i][0] == '-'; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--")) { i++; break; }
        if (!strcmp(a, "-v")) show_messages = 1;
        else if (!strcmp(a, "-m") && i + 1 < argc) m.mib = (unsigned)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(a, "--files") && i + 1 < argc) files = argv[++i];      /* for the tests */
        else if (!strcmp(a, "--reset")) begin_anew = 1;
        else return usage(!strcmp(a, "--help") || !strcmp(a, "-h") ? 0 : 2);
    }
    const char *path = disk_path();
    if (!path) { fprintf(stderr, "linux: you have no home folder\n"); return 125; }
    if (begin_anew) return reset(path);

    m.kernel = in_pack("kernel");
    m.initrd = in_pack("initrd.gz");
    if (machine_make(&m) != 0) return 125;
    if (access(path, F_OK) != 0 && make_disk(path) != 0) return 125;
    struct disk *d = disk_open(path);
    if (!d) {
        fprintf(stderr, errno == EBUSY ? "linux: Linux is already running in another window\n" :
                errno == EINVAL ? "linux: %s is damaged (linux --reset makes a new one)\n" : "linux: cannot open %s\n", path);
        return 125;
    }
    if (session_prepare(argv + i) != 0 || device_add(disk_device(d)) != 0 || device_add(link_device(session_received)) != 0 ||
        device_add(random_device()) != 0 || device_add(files_device(path)) != 0) {
        fprintf(stderr, "linux: cannot start its devices\n");
        return 125;
    }
    struct device *cable = net_device();
    if (!cable || device_add(cable) != 0) fprintf(stderr, "linux: LeptOS's network does not answer: Linux has none now\n");
    int r = machine_run(), status = session_status();
    disk_flush(d);
    files_end();
    if (r == 0 && status >= 0) return status;
    if (*session_trouble()) fprintf(stderr, "linux: %s\n", session_trouble());
    else if (r != 0 || status < 0) {
        serial_last();
        fprintf(stderr, "linux: Linux stopped before the command had ended\n");
    }
    return 125;
}
