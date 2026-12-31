/*
 * testd - the test service: does what the devkit's leptos-test, on the PC
 * that runs this virtual machine, asks for over the machine's second serial
 * port (COM2): runs commands as any user, takes and gives files, presses
 * keys and moves the mouse. docs/testing.md.
 *
 * It asks nobody for a password. What protects a machine with testd is that
 * only the PC holding the virtual machine is at the other end of its serial
 * port: there is no network in this. On a real computer, where a cable could
 * be, it does not start (--real-machine makes it).
 *
 * The line: frames, both ways,
 *
 *     02 'T' 'D'  type  flags  id(4)  length(4)  crc(4)  payload
 *
 * numbers little-endian; the crc32 is of type..length and the payload. With
 * FLAG_ZLIB the payload is its unpacked length (4) and a zlib stream. An
 * answer has its request's id. One request at a time; only 'H' and 'C' may
 * come while a command runs, and both end it.
 *
 *   H             hello            -> h  "key=value" lines about the machine
 *   R  timeout_ms(4), then user, folder, command, each ending in NUL
 *                 run /bin/sh -c   -> o, e  its output ...  x  kind(1) code(4)
 *                                     kind 0: exit code, 1: signal, 2: timeout,
 *                                     3: cancelled
 *   C             cancel the command (its x comes)
 *   P  mode(4), then owner ("": root), path   put a file: then D ..., F
 *   D  bytes                       -> k
 *   F             the file is whole: it takes its place  -> k
 *   G  path       get a file       -> d ...  k
 *   K  records of 4: scancode, 1 pressed | 2 extended, pause_ms(2)   -> k
 *   M  records of 8: 1 place | 2 buttons | 3 wheel, value, x(2), y(2),
 *                    pause_ms(2);  x, y: 0..65535 across the screen   -> k
 *   anything that failed           -> !  why
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>

#include <ldaemon.h>
#include <rat/abi.h>
#include <rat/hwinfo.h>
#include <rat/input.h>
#include <rat/serial.h>
#include <rat/window.h>

#define VERSION   "1.0"
#define HEAD      17
#define FLAG_ZLIB 1
#define FRAME_MAX 65536                 /* a payload, packed or not */
#define PIECE     16384                 /* of output or a file, in one frame */

/* ---- LeptOS's services ------------------------------------------------------ */

static int64_t syscall2(uint64_t number, uint64_t a, uint64_t b)
{
    int64_t r;
    __asm__ volatile("int $0x80" : "=a"(r) : "a"(number), "D"(a), "S"(b) : "memory");
    return r;
}

static int64_t syscall4(uint64_t number, uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    int64_t r;
    __asm__ volatile("int $0x80" : "=a"(r) : "a"(number), "D"(a), "S"(b), "d"(c), "c"(d) : "memory");
    return r;
}

static int64_t ask(const char *service, const void *q, size_t qlen, void *a, size_t alen)
{
    int64_t pid = syscall2(SYS_LOOKUP, (uint64_t)service, 0);
    if (pid < 0)
        return pid;
    struct rat_call c = { .request = (uint64_t)q, .request_len = qlen, .reply = (uint64_t)a, .reply_len = alen };
    return syscall2(SYS_CALL, (uint64_t)pid, (uint64_t)&c);
}

static void pause_ms(unsigned ms)
{
    struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000 };
    while (nanosleep(&t, &t) != 0 && errno == EINTR)
        ;
}

static uint64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

/* A pipe that the programs it starts do not inherit. */
static int own_pipe(int ends[2])
{
    if (pipe(ends) != 0)
        return -1;
    fcntl(ends[0], F_SETFD, FD_CLOEXEC);
    fcntl(ends[1], F_SETFD, FD_CLOEXEC);
    return 0;
}

/* ---- The line --------------------------------------------------------------- */

static uint32_t get32(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint32_t get16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }

static void put32(uint8_t *p, uint32_t v)
{
    for (int i = 0; i < 4; i++)
        p[i] = (uint8_t)(v >> 8 * i);
}

static void line_write(const uint8_t *p, size_t n)
{
    static struct { struct serial_request rq; uint8_t data[SERIAL_DATA_MAX]; } out;
    while (n) {
        size_t k = n < sizeof out.data ? n : sizeof out.data;
        struct serial_reply rp = { 0 };
        out.rq = (struct serial_request){ .op = SERIAL_WRITE, .length = (uint32_t)k };
        memcpy(out.data, p, k);
        if (ask("serial", &out, sizeof out.rq + k, &rp, sizeof rp) < 0 || rp.status < 0)
            return;                     /* the other side notices: no answer */
        p += k;
        n -= k;
    }
}

/* The driver gives bytes to one waiting reader, and has room for only 4 KB:
   a process of its own takes them as they come, into a pipe that the rest
   can poll. (Not a thread: the driver answers a read when bytes come, and
   the kernel may then give that answer to another thread's call: devkit
   docs/threads.md.) */
static int from_line;

static void line_reader(int to)
{
    static struct { struct serial_reply rp; uint8_t data[SERIAL_DATA_MAX]; } in;
    for (;;) {
        struct serial_request rq = { .op = SERIAL_READ, .length = sizeof in.data };
        int64_t n = ask("serial", &rq, sizeof rq, &in, sizeof in);
        if (n < (int64_t)sizeof in.rp || in.rp.status <= 0) {
            pause_ms(100);              /* a reader that ended is still noted: until the next byte */
            continue;
        }
        for (int64_t at = 0; at < in.rp.status; ) {
            ssize_t k = write(to, in.data + at, (size_t)(in.rp.status - at));
            if (k > 0)
                at += k;
            else if (errno != EINTR)
                return;                 /* testd has ended */
        }
    }
}

static void send_frame(char type, uint32_t id, const void *payload, size_t n)
{
    static uint8_t f[HEAD + 4 + FRAME_MAX + 1024];
    uint8_t *body = f + HEAD;
    uint8_t flags = 0;
    uLongf packed = sizeof f - HEAD - 4;
    if (n > 128 && compress2(body + 4, &packed, payload, n, 6) == Z_OK && packed + 4 < n) {
        flags = FLAG_ZLIB;
        put32(body, (uint32_t)n);
        n = packed + 4;
    } else if (n) {
        memcpy(body, payload, n);
    }
    f[0] = 2; f[1] = 'T'; f[2] = 'D';
    f[3] = (uint8_t)type;
    f[4] = flags;
    put32(f + 5, id);
    put32(f + 9, (uint32_t)n);
    put32(f + 13, (uint32_t)crc32(crc32(0, f + 3, 10), body, (uInt)n));
    line_write(f, HEAD + n);
}

static void __attribute__((format(printf, 2, 3))) fail(uint32_t id, const char *fmt, ...)
{
    char s[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(s, sizeof s, fmt, ap);
    va_end(ap);
    send_frame('!', id, s, n < (int)sizeof s ? (size_t)n : sizeof s - 1);
}

struct frame {
    char type;
    uint32_t id, length;
    uint8_t data[FRAME_MAX + 1];        /* and a NUL, for the texts */
};

static uint8_t got[2 * (HEAD + FRAME_MAX)];
static size_t got_len;

/* What has come (it waits at most `ms`; -1: until something does). */
static void line_fill(int ms)
{
    struct pollfd p = { .fd = from_line, .events = POLLIN };
    if (poll(&p, 1, ms) <= 0)
        return;
    ssize_t n = read(from_line, got + got_len, sizeof got - got_len);
    if (n == 0) {
        ldaemon_log("the serial port's reader has ended");
        exit(1);                        /* svcd starts it all again */
    }
    if (n > 0)
        got_len += (size_t)n;
}

/* The next whole frame of `got`. What is not one, or is damaged, is skipped
   byte by byte: the other side may have been cut off anywhere. */
static int line_take(struct frame *f)
{
    size_t at = 0;
    int found = 0;
    while (got_len - at >= HEAD) {
        const uint8_t *h = got + at;
        uint32_t n = get32(h + 9);
        if (h[0] != 2 || h[1] != 'T' || h[2] != 'D' || n > FRAME_MAX) {
            at++;
            continue;
        }
        if (got_len - at < HEAD + n)
            break;
        if (get32(h + 13) != (uint32_t)crc32(crc32(0, h + 3, 10), h + HEAD, n)) {
            at++;
            continue;
        }
        f->type = (char)h[3];
        f->id = get32(h + 5);
        f->length = n;
        found = 1;
        if (h[4] & FLAG_ZLIB) {
            uLongf room = FRAME_MAX;
            found = n > 4 && uncompress(f->data, &room, h + HEAD + 4, n - 4) == Z_OK && room == get32(h + HEAD);
            f->length = (uint32_t)room;
        } else {
            memcpy(f->data, h + HEAD, n);
        }
        at += HEAD + n;
        if (found) {
            f->data[f->length] = '\0';
            break;
        }
    }
    memmove(got, got + at, got_len - at);
    got_len -= at;
    return found;
}

/* The texts of a payload from `at` on, each ending in NUL; 0 if one is missing. */
static int texts(const struct frame *f, size_t at, const char **out, int count)
{
    for (int i = 0; i < count; i++) {
        const uint8_t *end = at < f->length ? memchr(f->data + at, '\0', f->length - at) : NULL;
        if (!end)
            return 0;
        out[i] = (const char *)f->data + at;
        at = (size_t)(end - f->data) + 1;
    }
    return 1;
}

/* ---- What it does ----------------------------------------------------------- */

static void hello(uint32_t id)
{
    char s[1024], os[128] = "";
    FILE *f = fopen("/etc/os-release", "r");
    while (f && fgets(s, sizeof s, f))
        if (sscanf(s, "PRETTY_NAME=\"%127[^\"]", os) == 1)
            break;
    if (f)
        fclose(f);
    struct win_session_request sq = { .op = WIN_SESSION };
    struct win_session_reply sr = { .status = -1 };
    const char *user = "";              /* nobody at the screen */
    if (ask("display", &sq, sizeof sq, &sr, sizeof sr) == sizeof sr && sr.status == 0 && sr.uid != WIN_NO_SESSION) {
        struct passwd *pw = getpwuid(sr.uid);
        user = pw ? pw->pw_name : "?";
    }
    struct win_shot_request hq = { .op = WIN_SHOT, .what = WIN_SHOT_SCREEN };
    struct win_shot_reply hr = { .status = -1 };
    if (ask("display", &hq, sizeof hq, &hr, sizeof hr) != sizeof hr)
        hr.status = -1;
    int n = snprintf(s, sizeof s, "testd=%s\nos=%s\nup_ms=%llu\nuser=%s\n", VERSION, os,
                     (unsigned long long)now_ms(), user);
    if (hr.status == 0)
        n += snprintf(s + n, sizeof s - (size_t)n, "width=%d\nheight=%d\n", hr.width, hr.height);
    else if (hr.status == RAT_EBUSY)
        n += snprintf(s + n, sizeof s - (size_t)n, "prompt=1\n");
    send_frame('h', id, s, (size_t)n);
}

/* All that is there of a command's output; -1: it has closed it. */
static int pass_on(int fd, char type, uint32_t id)
{
    static uint8_t b[PIECE];
    ssize_t n = read(fd, b, sizeof b);
    if (n > 0)
        send_frame(type, id, b, (size_t)n);
    return n > 0 ? 1 : n == 0 ? -1 : errno == EAGAIN || errno == EINTR ? 0 : -1;
}

static pid_t start(const char *user, const char *folder, const char *command, int out, int err, char *why, size_t room)
{
    struct passwd *pw = getpwnam(*user ? user : "root");
    if (!pw) {
        snprintf(why, room, "no user '%s'", user);
        return -1;
    }
    char home[300], name[100], logname[100], shell[] = "SHELL=/bin/sh", term[] = "TERM=dumb";
    char path[] = "PATH=/bin:/sbin:/usr/local/bin";
    snprintf(home, sizeof home, "HOME=%s", pw->pw_dir);
    snprintf(name, sizeof name, "USER=%s", pw->pw_name);
    snprintf(logname, sizeof logname, "LOGNAME=%s", pw->pw_name);
    char *env[] = { path, home, name, logname, shell, term, NULL };
    char *argv[] = { (char *)"sh", (char *)"-c", (char *)command, NULL };

    posix_spawnattr_t a;
    posix_spawn_file_actions_t fa;
    sigset_t none, usual;
    sigemptyset(&none);
    sigemptyset(&usual);
    sigaddset(&usual, SIGPIPE);
    posix_spawnattr_init(&a);
    posix_spawnattr_setflags(&a, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
    posix_spawnattr_setpgroup(&a, 0);   /* its own group: to end all of it */
    posix_spawnattr_setsigmask(&a, &none);
    posix_spawnattr_setsigdefault(&a, &usual);
    if (pw->pw_uid != 0)
        posix_spawnattr_setuser_np(&a, pw->pw_uid, pw->pw_gid);
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&fa, out, 1);
    posix_spawn_file_actions_adddup2(&fa, err, 2);
    /* LeptOS's posix_spawn has no file action for the folder: it starts in ours. */
    pid_t pid;
    int r = 0;
    if (chdir(*folder ? folder : pw->pw_dir) != 0) {
        r = errno;
        if (!*folder)                   /* one who never logged in has no home yet */
            r = chdir("/") != 0 ? errno : 0;
    }
    if (r == 0)
        r = posix_spawn(&pid, "/bin/sh", &fa, &a, argv, env);
    (void)!chdir("/");
    posix_spawn_file_actions_destroy(&fa);
    posix_spawnattr_destroy(&a);
    if (r == 0)
        return pid;
    snprintf(why, room, "cannot start a shell in %s: %s", *folder ? folder : "/", strerror(r));
    return -1;
}

enum { ENDED, SIGNALLED, TIMED_OUT, CANCELLED };

/* 1: `next` holds a request that came meanwhile (a new hello). */
static int run(const struct frame *f, struct frame *next)
{
    const char *t[3];
    char why[300];
    int o[2], e[2];
    if (f->length < 4 || !texts(f, 4, t, 3))
        return fail(f->id, "a damaged request"), 0;
    uint32_t id = f->id, timeout = get32(f->data);
    if (own_pipe(o) != 0)
        return fail(id, "no pipe: %s", strerror(errno)), 0;
    if (own_pipe(e) != 0) {
        close(o[0]);
        close(o[1]);
        return fail(id, "no pipe: %s", strerror(errno)), 0;
    }
    pid_t pid = start(t[0], t[1], t[2], o[1], e[1], why, sizeof why);
    close(o[1]);
    close(e[1]);
    if (pid < 0) {
        close(o[0]);
        close(e[0]);
        return fail(id, "%s", why), 0;
    }
    fcntl(o[0], F_SETFL, O_NONBLOCK);
    fcntl(e[0], F_SETFL, O_NONBLOCK);

    int kind = ENDED, status = 0, over = 0, more = 0, open_out = 1, open_err = 1;
    uint64_t end = timeout ? now_ms() + timeout : 0, last = 0;
    while (!over || ((open_out || open_err) && now_ms() < last)) {
        struct pollfd p[3] = {
            { .fd = from_line, .events = POLLIN },
            { .fd = open_out ? o[0] : -1, .events = POLLIN },
            { .fd = open_err ? e[0] : -1, .events = POLLIN },
        };
        poll(p, 3, 50);
        if (p[1].revents)
            open_out = pass_on(o[0], 'o', id) >= 0;
        if (p[2].revents)
            open_err = pass_on(e[0], 'e', id) >= 0;
        if (p[0].revents)
            line_fill(0);
        if (!more && line_take(next)) {
            more = next->type != 'C';   /* the PC has given this command up */
            if (kind == ENDED && !over)
                kind = CANCELLED;
        }
        if (kind == ENDED && !over && end && now_ms() >= end)
            kind = TIMED_OUT;
        if (kind != ENDED && !over)
            kill(-pid, SIGKILL);
        /* Something it left in the background may keep the output open: a
           moment for what is still in the pipe, and that is all. */
        if (!over && waitpid(pid, &status, WNOHANG) == pid) {
            over = 1;
            last = now_ms() + 200;
        }
    }
    close(o[0]);
    close(e[0]);
    uint8_t x[5] = { (uint8_t)kind };
    if (kind == ENDED && WIFSIGNALED(status))
        x[0] = SIGNALLED;
    put32(x + 1, (uint32_t)(WIFSIGNALED(status) ? WTERMSIG(status) : WEXITSTATUS(status)));
    send_frame('x', id, x, sizeof x);
    return more;
}

/* A file being put: written beside its place, and renamed when it is whole. */
static struct { int fd; mode_t mode; uid_t uid; gid_t gid; char path[1024], part[1040]; } putting = { .fd = -1 };

static void put_drop(void)
{
    if (putting.fd >= 0) {
        close(putting.fd);
        unlink(putting.part);
        putting.fd = -1;
    }
}

static void put_start(const struct frame *f)
{
    const char *t[2];
    struct stat st;
    put_drop();
    if (f->length < 4 || !texts(f, 4, t, 2) || strlen(t[1]) >= sizeof putting.path)
        return fail(f->id, "a damaged request");
    struct passwd *pw = getpwnam(*t[0] ? t[0] : "root");
    if (!pw)
        return fail(f->id, "no user '%s'", t[0]);
    if (stat(t[1], &st) == 0 && S_ISDIR(st.st_mode))
        return fail(f->id, "%s is a folder", t[1]);
    putting.mode = get32(f->data) & 07777;
    putting.uid = pw->pw_uid;
    putting.gid = pw->pw_gid;
    strcpy(putting.path, t[1]);
    snprintf(putting.part, sizeof putting.part, "%s.testd-part", t[1]);
    putting.fd = open(putting.part, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (putting.fd < 0)
        return fail(f->id, "cannot write %s: %s", t[1], strerror(errno));
    send_frame('k', f->id, NULL, 0);
}

static void put_data(const struct frame *f)
{
    if (putting.fd < 0)
        return fail(f->id, "no file is being put");
    for (size_t at = 0; at < f->length; ) {
        ssize_t n = write(putting.fd, f->data + at, f->length - at);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            int why = errno;
            put_drop();
            return fail(f->id, "cannot write %s: %s", putting.path, strerror(why));
        }
        at += (size_t)n;
    }
    send_frame('k', f->id, NULL, 0);
}

static void put_end(const struct frame *f)
{
    if (putting.fd < 0)
        return fail(f->id, "no file is being put");
    int bad = chown(putting.part, putting.uid, putting.gid) != 0 || chmod(putting.part, putting.mode) != 0;
    int why = errno;
    if (close(putting.fd) != 0 && !bad) {
        bad = 1;
        why = errno;
    }
    putting.fd = -1;
    if (!bad && rename(putting.part, putting.path) != 0) {
        bad = 1;
        why = errno;
    }
    if (bad) {
        unlink(putting.part);
        return fail(f->id, "cannot write %s: %s", putting.path, strerror(why));
    }
    send_frame('k', f->id, NULL, 0);
}

static void get_file(const struct frame *f)
{
    static uint8_t b[PIECE];
    const char *path = (const char *)f->data;
    struct stat st;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return fail(f->id, "cannot read %s: %s", path, strerror(errno));
    ssize_t n;
    if (fstat(fd, &st) == 0 && S_ISDIR(st.st_mode)) {
        errno = EISDIR;
        n = -1;
    } else {
        while ((n = read(fd, b, sizeof b)) > 0)
            send_frame('d', f->id, b, (size_t)n);
    }
    int why = errno;
    close(fd);
    if (n < 0)
        return fail(f->id, "cannot read %s: %s", path, strerror(why));
    send_frame('k', f->id, NULL, 0);
}

static int feed(const struct input_feed *q)
{
    int64_t r = -1;
    return ask("input", q, sizeof *q, &r, sizeof r) == sizeof r && r == 0;
}

static void keys(const struct frame *f)
{
    for (size_t at = 0; at + 4 <= f->length; at += 4) {
        const uint8_t *k = f->data + at;
        struct input_feed q = { .kind = INPUT_FEED_KEY, .scancode = k[0], .pressed = k[1] & 1, .extended = k[1] >> 1 & 1 };
        if (!feed(&q))
            return fail(f->id, "the input service refused a key");
        pause_ms(get16(k + 2));
    }
    send_frame('k', f->id, NULL, 0);
}

static void mouse(const struct frame *f)
{
    static uint8_t buttons;
    for (size_t at = 0; at + 8 <= f->length; at += 8) {
        const uint8_t *m = f->data + at;
        int ok = 0;
        if (m[0] == 1) {
            struct win_pointer_request q = { .op = WIN_POINTER, .x = get16(m + 2), .y = get16(m + 4) };
            struct win_pointer_reply r = { .status = -1 };
            ok = ask("display", &q, sizeof q, &r, sizeof r) == sizeof r && r.status == 0;
        } else {
            struct input_feed q = { .kind = INPUT_FEED_MOUSE };
            if (m[0] == 2)
                buttons = m[1];
            else
                q.mouse.wheel = (int8_t)m[1];
            q.mouse.buttons = buttons;
            ok = feed(&q);
        }
        if (!ok)
            return fail(f->id, "the mouse could not be moved");
        pause_ms(get16(m + 6));
    }
    send_frame('k', f->id, NULL, 0);
}

/* ---- The service ------------------------------------------------------------ */

static int in_a_virtual_machine(void)
{
    uint32_t a = 1, b, c = 0, d;
    __asm__ volatile("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
    if (c >> 31)
        return 1;                       /* "a hypervisor is present": processors never set it */
    /* VirtualBox sets it only for some systems. Then by the devices that
       only virtual machines have: a PCI function (or its board) made by
       VirtualBox, VMware, QEMU (two numbers) or Parallels. */
    static const uint32_t makers[] = { 0x80EE, 0x15AD, 0x1AF4, 0x1234, 0x1AB8 };
    struct rat_hw_pci pci;
    for (uint64_t i = 0; syscall4(SYS_HWINFO, RAT_HW_PCI, i, (uint64_t)&pci, sizeof pci) >= 0; i++)
        for (size_t k = 0; k < sizeof makers / sizeof makers[0]; k++)
            if ((pci.config[0] & 0xFFFF) == makers[k] || (pci.config[11] & 0xFFFF) == makers[k])
                return 1;
    return 0;
}

/* LeptOS 2027.1 starts a demonstration on this port at every boot, serecho,
   which answers each line with itself: it would take every other byte. */
static void end_serecho(void)
{
    static struct rat_procinfo list[RAT_PROCSTAT_MAX];
    struct rat_procstat st = { .buffer = (uint64_t)list, .max = RAT_PROCSTAT_MAX };
    if (syscall2(SYS_PROCSTAT, (uint64_t)&st, 0) < 0)
        return;
    for (uint64_t i = 0; i < st.count; i++)
        if (list[i].uid == 0 && strncmp(list[i].name, "serecho", sizeof list[i].name) == 0) {
            kill((pid_t)list[i].pid, SIGKILL);
            ldaemon_log("serecho had the port: ended");
        }
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (geteuid() != 0) {
        ldaemon_log("only root may run this");
        return 1;
    }
    if (!in_a_virtual_machine() && !(argc > 1 && strcmp(argv[1], "--real-machine") == 0)) {
        ldaemon_log("this is not a virtual machine: testd does not start here. It would make whoever is at "
                    "the second serial port root. Remove it: pkg remove testd");
        return 0;                       /* not a failure: svcd shall not try again */
    }
    if (syscall2(SYS_LOOKUP, (uint64_t)"serial", 0) < 0) {
        ldaemon_log("this machine has no second serial port (COM2): nothing to listen to");
        return 0;
    }
    signal(SIGPIPE, SIG_IGN);
    end_serecho();

    int ends[2];
    pid_t reader = -1;
    if (own_pipe(ends) != 0 || (reader = fork()) < 0) {
        ldaemon_log("cannot start: %s", strerror(errno));
        return 1;
    }
    if (reader == 0) {
        close(ends[0]);
        line_reader(ends[1]);
        _exit(0);
    }
    close(ends[1]);
    from_line = ends[0];
    ldaemon_log("testd %s: listening on COM2. Whoever holds it is root here", VERSION);

    static struct frame a, b;
    struct frame *f = &a, *next = &b;
    for (;;) {
        while (!line_take(f))
            line_fill(-1);
    again:
        switch (f->type) {
        case 'H': put_drop(); hello(f->id); break;
        case 'P': put_start(f); break;
        case 'D': put_data(f); break;
        case 'F': put_end(f); break;
        case 'G': get_file(f); break;
        case 'K': keys(f); break;
        case 'M': mouse(f); break;
        case 'C': break;                /* it has just ended by itself */
        case 'R':
            if (run(f, next)) {
                struct frame *was = f;
                f = next;
                next = was;
                goto again;
            }
            break;
        default: fail(f->id, "testd %s does not know '%c'", VERSION, f->type);
        }
    }
}
