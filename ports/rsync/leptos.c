/*
 * leptos.c - what rsync needs and LeptOS has not, or has differently.
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef __LeptOS__
const size_t posix_stack_size = 1024 * 1024;    /* 16 KiB otherwise */

/* Used only with descriptors rsync gets from openat() and O_NOFOLLOW, which
   the port leaves out (rsync.h): here for the linker. */
int fchmod(int fd, mode_t mode) { (void)fd; (void)mode; errno = ENOSYS; return -1; }
int fchown(int fd, uid_t u, gid_t g) { (void)fd; (void)u; (void)g; errno = ENOSYS; return -1; }
int fchdir(int fd) { (void)fd; errno = ENOSYS; return -1; }
int chroot(const char *path) { (void)path; errno = ENOSYS; return -1; }
#endif

/*
 * An rsync that receives from an rsync:// server forks, and both halves use
 * the connection; but on LeptOS a forked child gets no sockets. Pipes it
 * does get. So the process that made the connection forks first and stays
 * behind to carry the bytes, and its child is rsync from here on, with
 * *f_in and *f_out. Only the child returns; the parent ends as it does.
 */
struct way {                    /* one direction */
    int from, to;               /* -1: closed */
    size_t start, end;
    char data[65536];
};

static pid_t child;

static void pass_on(int sig) { kill(child, sig); }

static void nonblocking(int fd)
{
    int fl = fcntl(fd, F_GETFL);
    if (fl >= 0) fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}

static int later(void) { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }

/* Move what can be moved now. When `from` ends and all is written, or `to`
   takes no more, the direction is closed. 1: something moved. */
static int carry(struct way *w, int sock)
{
    int moved = 0, n;
    while (w->from >= 0 || w->end > w->start) {
        if (w->start == w->end) {
            n = read(w->from, w->data, sizeof w->data);
            if (n < 0 && later()) return moved;
            if (n <= 0) {
                if (w->from != sock) close(w->from);
                w->from = -1;
                break;
            }
            w->start = 0;
            w->end = n;
        }
        n = write(w->to, w->data + w->start, w->end - w->start);
        if (n < 0 && later()) return moved;
        if (n <= 0) {
            w->start = w->end = 0;
            if (w->from >= 0 && w->from != sock) close(w->from);
            w->from = -1;
            break;
        }
        w->start += n;
        moved = 1;
    }
    if (w->to == sock) shutdown(sock, SHUT_WR);
    else close(w->to);
    w->to = -1;
    return 1;
}

static void relay(int sock, int to_child, int from_child)
{
    static struct way down, up;
    int status = 0;

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, SIG_IGN);            /* Ctrl-C reaches the child as well */
    signal(SIGTERM, pass_on);
    signal(SIGHUP, pass_on);
    nonblocking(sock);
    nonblocking(to_child);
    nonblocking(from_child);
    down.from = sock;
    down.to = to_child;
    up.from = from_child;
    up.to = sock;
    /* The child closing its end is the end: what the server may still send
       is for nobody. */
    while (up.to >= 0) {
        struct pollfd p[4];
        int n = 0, moved = carry(&up, sock);
        if (down.to >= 0) moved |= carry(&down, sock);
        if (moved || up.to < 0) continue;
        if (up.start < up.end) p[n++] = (struct pollfd){ up.to, POLLOUT, 0 };
        else p[n++] = (struct pollfd){ up.from, POLLIN, 0 };
        if (down.to >= 0) {
            if (down.start < down.end) p[n++] = (struct pollfd){ down.to, POLLOUT, 0 };
            else p[n++] = (struct pollfd){ down.from, POLLIN, 0 };
        }
        poll(p, n, -1);
    }
    if (down.to >= 0) close(down.to);
    while (waitpid(child, &status, 0) < 0 && errno == EINTR) {}
    close(sock);
    _exit(WIFEXITED(status) ? WEXITSTATUS(status) : 20);    /* RERR_SIGNAL */
}

int leptos_relay(int sock, int *f_in, int *f_out)
{
    int in[2], out[2];
    void (*reaper)(int);
    if (pipe(in) < 0 || pipe(out) < 0) return -1;
    /* rsync's handler would collect the child's status before relay() does. */
    reaper = signal(SIGCHLD, SIG_DFL);
    child = fork();
    if (child < 0) return -1;
    if (child > 0) {
        close(in[0]);
        close(out[1]);
        relay(sock, in[1], out[0]);
    }
    signal(SIGCHLD, reaper);
    close(sock);
    close(in[1]);
    close(out[0]);
    nonblocking(in[0]);
    nonblocking(out[1]);
    *f_in = in[0];
    *f_out = out[1];
    return 0;
}
