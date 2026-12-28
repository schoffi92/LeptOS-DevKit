/*
 * sys.c - LeptOS's screen, input and clipboard servers (sys.h), and two
 * functions the C library lacks.
 */
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/utsname.h>

#include <rat/input.h>
#include <rat/window.h>

#include "sys.h"

/* A kernel call (rat/abi.h): int 0x80, the number and the result in rax. */
static int64_t kcall(uint64_t n, uint64_t a, uint64_t b, uint64_t c)
{
    int64_t r;
    __asm__ volatile("int $0x80" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c) : "memory", "cc");
    return r;
}

int64_t sys_lookup(const char *name) { return kcall(SYS_LOOKUP, (uintptr_t)name, 0, 0); }
int64_t sys_getpid(void) { return kcall(SYS_GETPID, 0, 0, 0); }
int64_t sys_send(int64_t pid, const struct rat_message *m)
{
    return kcall(SYS_SEND, pid, (uintptr_t)m, 0);
}

int64_t sys_ask(const char *name, const void *request, size_t request_len, void *reply,
                size_t reply_len)
{
    int64_t pid = sys_lookup(name);
    if (pid < 0) return pid;
    struct rat_call c = { (uintptr_t)request, request_len, (uintptr_t)reply, reply_len };
    return kcall(SYS_CALL, pid, (uintptr_t)&c, 0);
}

int sys_random(void *buffer, size_t len)
{
    return kcall(SYS_GETRANDOM, (uintptr_t)buffer, len, 0) < 0 ? -1 : 0;
}

/* LibVNCServer asks for the host's name; the C library has only uname. */
int gethostname(char *name, size_t len)
{
    struct utsname u;
    if (!len || uname(&u) != 0) return -1;
    strncpy(name, u.nodename, len - 1);
    name[len - 1] = '\0';
    return 0;
}

/* ---- The screen ---------------------------------------------------------- */

static int ask_shot(uint64_t shm_id, struct win_shot_reply *r)
{
    struct win_shot_request q = { WIN_SHOT, WIN_SHOT_SCREEN, shm_id };
    int64_t n = sys_ask("display", &q, sizeof q, r, sizeof *r);
    if (n < 0) return n;
    return n < (int64_t)sizeof *r ? RAT_EIO : r->status;
}

void shot_free(struct shot *s)
{
    if (s->pixels) kcall(SYS_SHM_UNMAP, (uintptr_t)s->pixels, 0, 0);
    s->pixels = NULL;
    s->shm_size = 0;
}

int shot_update(struct shot *s)
{
    struct win_shot_reply r;
    /* Twice: the size may change between the question and the copy. */
    for (int again = 0; again < 3; again++) {
        int e = s->pixels ? ask_shot(s->shm_id, &r) : RAT_EINVAL;
        if (e != RAT_EINVAL) {
            if (e == 0) { s->width = r.width; s->height = r.height; }
            return e;
        }
        e = ask_shot(0, &r);
        if (e < 0) return e;
        uint64_t need = (uint64_t)r.width * r.height * 4;
        if (r.width <= 0 || r.height <= 0) return RAT_EIO;
        shot_free(s);
        struct rat_shm m;
        int64_t k = kcall(SYS_SHM_CREATE, need, (uintptr_t)&m, 0);
        if (k < 0) return k;
        s->pixels = (uint32_t *)m.address;
        s->shm_id = m.id;
        s->shm_size = m.size;
        struct rat_shm_grant g = { m.id, sys_lookup("display"), 0 };
        k = kcall(SYS_SHM_GRANT, (uintptr_t)&g, 0, 0);
        if (k < 0) { shot_free(s); return k; }
    }
    return RAT_EAGAIN;
}

/* ---- Keyboard and mouse ---------------------------------------------------- */

static int feed(const struct input_feed *f)
{
    int64_t status = RAT_EIO, n = sys_ask("input", f, sizeof *f, &status, sizeof status);
    return n < 0 ? n : status;
}

int feed_key(int scancode, int extended, int pressed)
{
    struct input_feed f = { .kind = INPUT_FEED_KEY, .scancode = scancode,
                            .extended = extended, .pressed = pressed };
    int r = feed(&f);
    /* A full mailbox loses keys: go no faster than the display server. */
    uint32_t uid;
    session_user(&uid);
    return r;
}

static uint64_t clock_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* When the display server last got input, by our clock: that or somewhat
   earlier (by as long as the question took). 0: it won't say. */
static uint64_t last_input_ms(void)
{
    struct win_idle_request q = { WIN_IDLE };
    struct win_idle_reply r = { RAT_EIO, 0 };
    uint64_t asked = clock_ms();
    int64_t n = sys_ask("display", &q, sizeof q, &r, sizeof r);
    return n < (int64_t)sizeof r || r.status < 0 || r.idle_ms > asked ? 0 : asked - r.idle_ms;
}

int feed_buttons(int buttons, int wheel)
{
    struct input_feed f = { .kind = INPUT_FEED_MOUSE, .mouse = { .buttons = buttons, .wheel = wheel } };
    /* Buttons go through inputd, the pointer straight to the display server:
       without waiting, a move made right after a click can overtake it, and
       the click lands elsewhere. So wait until the server has had input
       later than all before this one; 2 of the 5 ms are for its answers. */
    usleep(5000);
    uint64_t start = clock_ms();
    int r = feed(&f);
    if (r < 0) return r;
    for (uint64_t last; (last = last_input_ms()) != 0 && last + 2 < start && clock_ms() < start + 200; )
        usleep(1000);
    return r;
}

/* A pixel as a fraction of the screen: the middle of the pixel's share, so
   that the display server's rounding comes out at the same pixel. */
static uint32_t fraction(int at, int size)
{
    if (size < 2 || at <= 0) return 0;
    if (at >= size - 1) return WIN_POINTER_RANGE;
    return ((uint64_t)at * 2 + 1) * WIN_POINTER_RANGE / ((uint64_t)(size - 1) * 2);
}

int feed_pointer(int x, int y, int width, int height)
{
    struct win_pointer_request q = { WIN_POINTER, fraction(x, width), fraction(y, height) };
    struct win_pointer_reply r = { RAT_EIO };
    int64_t n = sys_ask("display", &q, sizeof q, &r, sizeof r);
    return n < 0 ? n : r.status;
}

int session_user(uint32_t *uid)
{
    struct win_session_request q = { WIN_SESSION };
    struct win_session_reply r;
    int64_t n = sys_ask("display", &q, sizeof q, &r, sizeof r);
    if (n < (int64_t)sizeof r || r.status < 0 || r.uid == WIN_NO_SESSION) return 0;
    *uid = r.uid;
    return 1;
}

/* ---- The clipboard --------------------------------------------------------- */

/* clipd's protocol, as LeptOS's libraries speak it (it has no header in the
   devkit): one item, of a kind; 3 is text. */
#define CLIP_SET  1
#define CLIP_GET  2
#define CLIP_TEXT 3
struct clip_request { uint32_t op, kind; char text[CLIP_MAX + 1]; };
struct clip_reply { int64_t kind; char text[CLIP_MAX + 1]; };

size_t utf8_cut(const char *text, size_t len, size_t max)
{
    if (len <= max) return len;
    while (max > 0 && ((unsigned char)text[max] & 0xC0) == 0x80) max--;
    return max;
}

int clip_get(char text[CLIP_MAX + 1])
{
    struct clip_request q = { .op = CLIP_GET };
    struct clip_reply r;
    text[0] = '\0';
    int64_t n = sys_ask("clip", &q, sizeof q, &r, sizeof r);
    if (n < 0) return n;
    if (n < (int64_t)sizeof r || r.kind != CLIP_TEXT) return 0;
    r.text[CLIP_MAX] = '\0';
    strcpy(text, r.text);
    return strlen(text);
}

int clip_set(const char *text, size_t len)
{
    struct clip_request q = { .op = CLIP_SET, .kind = CLIP_TEXT };
    int64_t status = 0;
    memcpy(q.text, text, utf8_cut(text, len, CLIP_MAX));
    int64_t n = sys_ask("clip", &q, sizeof q, &status, sizeof status);
    return n < 0 ? n : status;
}
