/*
 * vncview - a VNC viewer for LeptOS: another computer's screen in a window,
 * with this one's keyboard, mouse and clipboard.
 *
 *   vncview [options] [[user@]host[:display] | [user@]host::port]
 *
 * libvncclient does VNC; with a user, SSH carries it (ssh.c). Three threads:
 *
 *   the main one   MGF: the connection's form, the window. It paints from
 *                  the frame buffer that the reader fills
 *   the reader     connects, logs in, and takes what the server sends. It
 *                  wakes the main thread with a message to our own process
 *   the writer     sends keys, the pointer and the clipboard, in order: a
 *                  slow network must not stop the window
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <rfb/rfbclient.h>
#include <gfx.h>
#include <leptos/dlfcn.h>
#include <mgf.h>

#include "keys.h"
#include "passwd.h"
#include "ssh.h"
#include "sys.h"

const size_t posix_stack_size = 512 * 1024;

#define MSG_WAKE     0x56430001         /* our message to ourselves */
#define RECENT_MAX   10
#define ERROR_MAX    800
#define SSH_WAIT_S   30                 /* for the server's first word */
#define ENCODINGS    "tight zrle zlibhex zlib hextile copyrect raw"
#define PICTURE_MAX  (64u << 20)        /* pixels: more is a broken server */

/* ---- A connection ---------------------------------------------------------- */

enum state { CONNECTING, ASKING, ASKING_KEY, RUNNING, ENDED };

struct server {
    char host[256];
    int port;
    char user[64];                      /* "": no SSH */
    int ssh_port;
    char key[256];
};

enum out_kind { OUT_KEY, OUT_POINTER, OUT_CLIP, OUT_REFRESH };

struct out {
    enum out_kind kind;
    uint32_t keysym, keycode;
    int down, x, y;
    char *text;
};
#define OUT_MAX 256

struct session {
    pthread_mutex_t lock;               /* everything here but the pixels */
    pthread_cond_t changed;
    enum state state;
    int quit;                           /* the main thread wants no more of it */
    int users;                          /* threads that hold this: the last frees it */
    int woken;                          /* a wake message is on its way */
    char error[ERROR_MAX];
    char *password;                     /* the answer to ASKING */
    int answered;
    char host_key[200];                 /* what ASKING_KEY is about */
    int trusted;                        /* its answer: 1 yes, 0 not yet */

    struct server to;
    struct ssh ssh;                     /* the reader's; the pid, with the lock */
    rfbClient *client;                  /* the reader's; others: while RUNNING */
    int width, height;
    int dx0, dy0, dx1, dy1;             /* what to paint again */
    int resized;

    struct out out[OUT_MAX];
    int out_first, out_count;

    pthread_mutex_t picture;            /* the buffer is not replaced meanwhile */
    uint32_t *pixels;

    pthread_mutex_t send;               /* one message at a time on the wire */
};

static struct { int view_only, actual_size; const char *passwd, *encodings, *key; } opt;
static __thread struct session *mine;   /* for the library's log */

static void wake(struct session *s)     /* with s->lock */
{
    if (s->woken) return;
    struct rat_message m = { .type = MSG_WAKE };
    s->woken = sys_send(sys_getpid(), &m) >= 0;
}

static void release(struct session *s)
{
    pthread_mutex_lock(&s->lock);
    int last = --s->users == 0;
    pthread_mutex_unlock(&s->lock);
    if (!last) return;
    if (s->client) {
        s->client->frameBuffer = NULL;
        rfbClientCleanup(s->client);
    }
    while (s->out_count--) {
        free(s->out[s->out_first].text);
        s->out_first = (s->out_first + 1) % OUT_MAX;
    }
    free(s->pixels);
    free(s->password);
    free(s);
}

/* The library says why something failed only in its log: the last line that
   is worth showing is kept. */
static void lib_log(const char *format, ...)
{
    char line[200];
    va_list ap;
    va_start(ap, format);
    vsnprintf(line, sizeof line, format, ap);
    va_end(ap);
    line[strcspn(line, "\r\n")] = '\0';
    if (mine && line[0]) {
        pthread_mutex_lock(&mine->lock);
        snprintf(mine->error, sizeof mine->error, "%s", line);
        pthread_mutex_unlock(&mine->lock);
    }
}

/* ---- The reader --------------------------------------------------------------- */

static struct session *of(rfbClient *c) { return rfbClientGetClientData(c, of); }

static int quitting(struct session *s)
{
    pthread_mutex_lock(&s->lock);
    int q = s->quit;
    pthread_mutex_unlock(&s->lock);
    return q;
}

/* Socket functions that notice when the user has closed the window. */
static int sock_recv(rfbClient *c, char *buf, unsigned len)
{
    struct session *s = of(c);
    for (;;) {
        if (quitting(s)) { errno = ECONNABORTED; return -1; }
        fd_set f;
        struct timeval t = { 0, 200000 };
        FD_ZERO(&f);
        FD_SET(c->sock, &f);
        int n = select(c->sock + 1, &f, NULL, NULL, &t);
        if (n > 0) return rfbDefaultSocketOps.recv(c, buf, len);
        if (n < 0 && errno != EINTR) return -1;
    }
}
static rfbBool sock_send(rfbClient *c, const char *buf, unsigned len)
{
    struct session *s = of(c);
    pthread_mutex_lock(&s->send);       /* (recursive: the writer may hold it) */
    rfbBool ok = rfbDefaultSocketOps.send(c, buf, len);
    pthread_mutex_unlock(&s->send);
    return ok;
}

/* The same through SSH. Reading just waits: closing the window ends dbclient,
   and with it the read. */
static rfbSocket ssh_connect(rfbClient *c, const char *host, int port)
{
    struct session *s = of(c);
    struct ssh new;
    char why[ERROR_MAX] = "", key[sizeof s->host_key];
    int ok = ssh_start(&new, s->to.user, s->to.host, s->to.ssh_port, s->to.key, s->to.port, why, sizeof why) == 0;
    pthread_mutex_lock(&s->lock);
    s->ssh = new;
    pthread_mutex_unlock(&s->lock);
    int left = SSH_WAIT_S * 5;
    while (ok && !quitting(s)) {
        enum ssh_news news = ssh_wait(&s->ssh, 200, key, sizeof key);
        if (news == SSH_CONNECTED) return s->ssh.out;
        if (news == SSH_QUESTION) {
            pthread_mutex_lock(&s->lock);
            memcpy(s->host_key, key, sizeof key);
            s->state = ASKING_KEY;
            wake(s);
            while (!s->trusted && !s->quit) pthread_cond_wait(&s->changed, &s->lock);
            int yes = s->trusted && !s->quit;
            s->state = CONNECTING;
            pthread_mutex_unlock(&s->lock);
            ssh_answer(&s->ssh, yes);
            left = SSH_WAIT_S * 5;
        } else if (news == SSH_ENDED) {
            if (!ssh_why(&s->ssh, s->to.user, s->to.host, s->to.key, why, sizeof why))
                snprintf(why, sizeof why, "The SSH login worked, but nothing answers on port %d there. Is the VNC "
                         "server running, and does the SSH server allow forwarding?", s->to.port);
            ok = 0;
        } else if (--left <= 0) {
            snprintf(why, sizeof why, "No answer within %d seconds.", SSH_WAIT_S);
            ok = 0;
        }
    }
    pthread_mutex_lock(&s->lock);
    snprintf(s->error, sizeof s->error, "%s", why);
    pthread_mutex_unlock(&s->lock);
    mine = NULL;                        /* the library has nothing to add */
    return RFB_INVALID_SOCKET;
}
static int ssh_recv(rfbClient *c, char *buf, unsigned len) { return ssh_read(&of(c)->ssh, buf, len); }
static rfbBool ssh_send(rfbClient *c, const char *buf, unsigned len)
{
    struct session *s = of(c);
    pthread_mutex_lock(&s->send);
    rfbBool ok = ssh_write(&s->ssh, buf, len) == 0;
    pthread_mutex_unlock(&s->send);
    return ok;
}
static void ssh_leave(rfbClient *c) { }                 /* the reader closes it, at its end */
static int ssh_ready(rfbClient *c, unsigned usecs) { return 1; }

static rfbBool new_picture(rfbClient *c)
{
    struct session *s = of(c);
    uint64_t n = (uint64_t)c->width * c->height;
    if (n == 0 || n > PICTURE_MAX) {
        rfbClientErr("The server says its screen is %dx%d: that cannot be shown", c->width, c->height);
        return FALSE;
    }
    uint32_t *new = calloc(n, 4);
    if (!new) { rfbClientErr("Not enough memory for a screen of %dx%d", c->width, c->height); return FALSE; }
    pthread_mutex_lock(&s->picture);
    uint32_t *old = s->pixels;
    s->pixels = new;
    c->frameBuffer = (uint8_t *)new;
    pthread_mutex_lock(&s->lock);
    s->width = c->width;
    s->height = c->height;
    s->resized = 1;
    wake(s);
    pthread_mutex_unlock(&s->lock);
    pthread_mutex_unlock(&s->picture);
    free(old);
    return TRUE;
}
static void got_rect(rfbClient *c, int x, int y, int w, int h)
{
    struct session *s = of(c);
    pthread_mutex_lock(&s->lock);
    if (s->dx1 <= s->dx0) { s->dx0 = x; s->dy0 = y; s->dx1 = x + w; s->dy1 = y + h; }
    else {
        if (x < s->dx0) s->dx0 = x;
        if (y < s->dy0) s->dy0 = y;
        if (x + w > s->dx1) s->dx1 = x + w;
        if (y + h > s->dy1) s->dy1 = y + h;
    }
    pthread_mutex_unlock(&s->lock);
}
static void got_update(rfbClient *c)
{
    struct session *s = of(c);
    pthread_mutex_lock(&s->lock);
    wake(s);
    pthread_mutex_unlock(&s->lock);
}

static pthread_mutex_t clip_lock = PTHREAD_MUTEX_INITIALIZER;
static char clip_last[CLIP_MAX + 1];    /* what both sides have */

static void got_clip(rfbClient *c, const char *text, int len)
{
    char cut[CLIP_MAX + 1];
    size_t n = 0;
    if (opt.view_only) return;
    for (int i = 0; i < len && text[i] && n < sizeof cut; i++) if (text[i] != '\r') cut[n++] = text[i];
    n = utf8_cut(cut, n, CLIP_MAX);
    if (!n) return;
    pthread_mutex_lock(&clip_lock);
    if (clip_set(cut, n) == 0) { memcpy(clip_last, cut, n); clip_last[n] = '\0'; }
    pthread_mutex_unlock(&clip_lock);
}
static void got_clip_latin1(rfbClient *c, const char *text, int len)
{
    char out[2 * (CLIP_MAX + 1)];
    int n = 0;
    for (int i = 0; i < len && text[i] && n < (int)sizeof out - 2; i++) {
        unsigned char b = text[i];
        if (b >= 0x80) { out[n++] = 0xC0 | b >> 6; b = 0x80 | (b & 0x3F); }
        out[n++] = b;
    }
    got_clip(c, out, n);
}

/* Called while logging in, only if the server wants a password. */
static char *want_password(rfbClient *c)
{
    struct session *s = of(c);
    if (opt.passwd) {
        char full[PASSWD_MAX + 1], view[PASSWD_MAX + 1];
        const char *why;
        if (passwd_load(opt.passwd, full, view, &why)) return strdup(full);
        rfbClientErr("%s: %s", opt.passwd, why);
        return NULL;
    }
    pthread_mutex_lock(&s->lock);
    if (!s->answered) {
        s->state = ASKING;
        wake(s);
        while (!s->answered && !s->quit) pthread_cond_wait(&s->changed, &s->lock);
        s->state = CONNECTING;
    }
    char *p = strdup(s->password ? s->password : "");
    pthread_mutex_unlock(&s->lock);
    return p;
}

static void *writer(void *arg);

/* From any thread. The child stays to be waited for: its pid is not another's. */
static void end_ssh(struct session *s)
{
    pthread_mutex_lock(&s->lock);
    if (s->ssh.pid > 0) kill(s->ssh.pid, SIGKILL);
    pthread_mutex_unlock(&s->lock);
}

static void *reader(void *arg)
{
    struct session *s = mine = arg;
    static const rfbSocketOps *base = &rfbDefaultSocketOps;
    rfbSocketOps ops = *base;           /* outlives the client: see the end */
    rfbClient *c = rfbGetClient(8, 3, 4);
    pthread_t w;
    int writing = 0;
    int ssh = s->to.user[0] != '\0';
    ops.recv = sock_recv;
    ops.send = sock_send;
    if (ssh) ops = (rfbSocketOps){ .connect = ssh_connect, .recv = ssh_recv, .send = ssh_send,
                                   .close = ssh_leave, .wait = ssh_ready };
    s->ssh.in = s->ssh.out = s->ssh.err = -1;
    if (c) {
        rfbClientSetClientData(c, of, s);
        rfbClientSetSocketOps(c, &ops);
        free(c->serverHost);
        c->serverHost = strdup(s->to.host);
        c->serverPort = s->to.port;
        c->format.redShift = 16;        /* XRGB, as our windows */
        c->format.greenShift = 8;
        c->format.blueShift = 0;
        c->appData.encodingsString = opt.encodings;
        c->appData.compressLevel = 3;
        c->appData.qualityLevel = 8;
        c->appData.useRemoteCursor = TRUE;      /* no pointer in the picture */
        c->connectTimeout = 15;
        c->canHandleNewFBSize = TRUE;
        c->MallocFrameBuffer = new_picture;
        c->GotFrameBufferUpdate = got_rect;
        c->FinishedFrameBufferUpdate = got_update;
        c->GetPassword = want_password;
        c->GotXCutText = got_clip_latin1;
        c->GotXCutTextUTF8 = got_clip;
        if (!rfbInitClient(c, NULL, NULL)) c = NULL;    /* (it freed it) */
    }
    if (c) {
        pthread_mutex_lock(&s->lock);
        s->client = c;
        s->state = RUNNING;
        s->error[0] = '\0';
        s->users++;
        wake(s);
        pthread_mutex_unlock(&s->lock);
        writing = pthread_create(&w, NULL, writer, s) == 0;
        if (!writing) release(s);
        while (writing && !quitting(s)) {
            int n = WaitForMessage(c, 500000);
            if (n < 0 || (n > 0 && !HandleRFBServerMessage(c))) break;
        }
    }
    char why[ERROR_MAX];
    int told = ssh && c && !quitting(s) && ssh_why(&s->ssh, s->to.user, s->to.host, s->to.key, why, sizeof why);
    pthread_mutex_lock(&s->lock);
    if (told) memcpy(s->error, why, sizeof why);
    s->state = ENDED;
    if (!s->error[0]) snprintf(s->error, sizeof s->error, "The server closed the connection.");
    pthread_cond_broadcast(&s->changed);
    wake(s);
    pthread_mutex_unlock(&s->lock);
    /* The writer may be in a write that only dbclient's end ends. */
    if (ssh) end_ssh(s);
    if (writing) pthread_join(w, NULL);
    if (ssh) {
        pthread_mutex_lock(&s->lock);
        struct ssh old = s->ssh;
        s->ssh.pid = 0;                 /* from here on nobody else ends it */
        pthread_mutex_unlock(&s->lock);
        ssh_close(&old);
        if (c) c->sock = RFB_INVALID_SOCKET;
    }
    if (c) rfbClientSetSocketOps(c, base);              /* ops goes with this stack */
    release(s);
    return NULL;
}

/* ---- The writer ------------------------------------------------------------------ */

static void put_out(struct session *s, struct out o)
{
    pthread_mutex_lock(&s->lock);
    struct out *last = s->out_count ? &s->out[(s->out_first + s->out_count - 1) % OUT_MAX] : NULL;
    if (s->state != RUNNING) free(o.text);
    else if (o.kind == OUT_POINTER && last && last->kind == OUT_POINTER && last->down == o.down)
        *last = o;                      /* only a move: the newest place will do */
    else if (s->out_count < OUT_MAX) {
        s->out[(s->out_first + s->out_count++) % OUT_MAX] = o;
        pthread_cond_broadcast(&s->changed);
    } else free(o.text);
    pthread_mutex_unlock(&s->lock);
}

static void *writer(void *arg)
{
    struct session *s = arg;
    rfbClient *c = s->client;
    int ok = 1;
    pthread_mutex_lock(&s->lock);
    while (ok) {
        while (!s->out_count && s->state == RUNNING && !s->quit) pthread_cond_wait(&s->changed, &s->lock);
        if (s->state != RUNNING || s->quit) break;
        struct out o = s->out[s->out_first];
        s->out_first = (s->out_first + 1) % OUT_MAX;
        s->out_count--;
        pthread_mutex_unlock(&s->lock);
        pthread_mutex_lock(&s->send);
        switch (o.kind) {
        case OUT_KEY:
            /* With the key's place, if the server takes that. */
            if (!o.keycode || !SupportsClient2Server(c, rfbQemuEvent)) {
                if (o.keysym) ok = SendKeyEvent(c, o.keysym, o.down);
            } else ok = SendExtendedKeyEvent(c, o.keysym, o.keycode, o.down);
            break;
        case OUT_POINTER: ok = SendPointerEvent(c, o.x, o.y, o.down); break;
        case OUT_REFRESH: ok = SendFramebufferUpdateRequest(c, 0, 0, c->width, c->height, FALSE); break;
        case OUT_CLIP:
            if (!SendClientCutTextUTF8(c, o.text, strlen(o.text))) {
                char latin1[CLIP_MAX + 1];              /* an older server */
                int n = 0;
                for (const unsigned char *p = (unsigned char *)o.text; *p; p++)
                    if (*p < 0x80) latin1[n++] = *p;
                    else if ((*p == 0xC2 || *p == 0xC3) && p[1]) { latin1[n++] = (*p << 6 & 0xC0) | (p[1] & 0x3F); p++; }
                    else if (*p >= 0xC0) latin1[n++] = '?';
                ok = SendClientCutText(c, latin1, n);
            }
        }
        pthread_mutex_unlock(&s->send);
        free(o.text);
        pthread_mutex_lock(&s->lock);
    }
    if (!ok) s->quit = 1;               /* broken: the reader is to stop too */
    pthread_mutex_unlock(&s->lock);
    release(s);
    return NULL;
}

/* ---- The picture's widget ----------------------------------------------------------- */

static struct session *cur;
static MgfWidget *win, *view;
static MgfMenu *menu;
static MgfMenuItem *item_actual;
static int shown_w, shown_h;            /* the remote screen, as last seen */
static int buttons, last_x, last_y;     /* the pointer, as last sent */

static struct pressed { uint8_t scancode, extended; uint32_t keysym, keycode; } pressed[32];
static int npressed;

/* Where the picture is in the widget: its place, and its size there. */
struct place { int x, y, w, h; };

static struct place place_of(int ww, int wh)
{
    struct place p = { 0, 0, shown_w, shown_h };
    if (!shown_w || !shown_h) return p;
    if (opt.actual_size || (ww == shown_w && wh == shown_h)) {
        /* Larger than the window: the pointer pulls it. Where it is across
           the window, the window is across the picture. */
        MgfRect g = mgf_geometry(view);
        int mx = mgf_user(view) ? ((int *)mgf_user(view))[0] : 0, my = mgf_user(view) ? ((int *)mgf_user(view))[1] : 0;
        if (mx < 0) mx = 0;
        if (my < 0) my = 0;
        if (mx >= g.w) mx = g.w - 1;
        if (my >= g.h) my = g.h - 1;
        p.x = ww >= shown_w ? (ww - shown_w) / 2 : -(int)((int64_t)(shown_w - ww) * mx / (ww > 1 ? ww - 1 : 1));
        p.y = wh >= shown_h ? (wh - shown_h) / 2 : -(int)((int64_t)(shown_h - wh) * my / (wh > 1 ? wh - 1 : 1));
        return p;
    }
    if ((int64_t)ww * shown_h <= (int64_t)wh * shown_w) { p.w = ww; p.h = (int64_t)ww * shown_h / shown_w; }
    else { p.h = wh; p.w = (int64_t)wh * shown_w / shown_h; }
    if (p.w < 1) p.w = 1;
    if (p.h < 1) p.h = 1;
    p.x = (ww - p.w) / 2;
    p.y = (wh - p.h) / 2;
    return p;
}

static uint32_t mix(uint32_t a, uint32_t b, unsigned f)         /* f: b's part of 256 */
{
    uint32_t rb = ((a & 0xFF00FF) * (256 - f) + (b & 0xFF00FF) * f) >> 8 & 0xFF00FF;
    uint32_t g = ((a & 0x00FF00) * (256 - f) + (b & 0x00FF00) * f) >> 8 & 0x00FF00;
    return rb | g;
}

static void view_paint(MgfWidget *w, MgfPainter *p)
{
    struct gfx_window scratch, *g;
    int dx, dy;
    struct place at = place_of(mgf_paint_width(p), mgf_paint_height(p));
    mgf_paint_fill(p, 0, 0, mgf_paint_width(p), at.y, 0);
    mgf_paint_fill(p, 0, at.y + at.h, mgf_paint_width(p), mgf_paint_height(p) - at.y - at.h, 0);
    mgf_paint_fill(p, 0, at.y, at.x, at.h, 0);
    mgf_paint_fill(p, at.x + at.w, at.y, mgf_paint_width(p) - at.x - at.w, at.h, 0);
    if (!cur || !(g = mgf_paint_gfx_begin(p, &scratch, &dx, &dy))) return;
    pthread_mutex_lock(&cur->picture);
    if (cur->pixels && cur->width == shown_w && cur->height == shown_h) {
        int x0 = at.x + dx, y0 = at.y + dy;             /* the picture, in g */
        int from = x0 < 0 ? 0 : x0, to = x0 + at.w > g->width ? g->width : x0 + at.w;
        for (int y = y0 < 0 ? 0 : y0; y < y0 + at.h && y < g->height && to > from; y++) {
            uint32_t *d = g->pixels + (size_t)y * g->width;
            if (at.w == shown_w && at.h == shown_h) {
                memcpy(d + from, cur->pixels + (size_t)(y - y0) * shown_w + (from - x0), (size_t)(to - from) * 4);
                continue;
            }
            /* Scaled: between the four pixels around each point (16.8). */
            int64_t sy = ((int64_t)(2 * (y - y0) + 1) * shown_h * 128) / at.h - 128;
            if (sy < 0) sy = 0;
            int iy = sy >> 8;
            const uint32_t *a = cur->pixels + (size_t)iy * shown_w;
            const uint32_t *b = iy + 1 < shown_h ? a + shown_w : a;
            for (int x = from; x < to; x++) {
                int64_t sx = ((int64_t)(2 * (x - x0) + 1) * shown_w * 128) / at.w - 128;
                if (sx < 0) sx = 0;
                int ix = sx >> 8, ix2 = ix + 1 < shown_w ? ix + 1 : ix;
                d[x] = mix(mix(a[ix], a[ix2], sx & 255), mix(b[ix], b[ix2], sx & 255), sy & 255);
            }
        }
    }
    pthread_mutex_unlock(&cur->picture);
    mgf_paint_gfx_end(p);
}

static void send_key(uint32_t keysym, uint32_t keycode, int down)
{
    if (cur && !opt.view_only) put_out(cur, (struct out){ .kind = OUT_KEY, .keysym = keysym, .keycode = keycode, .down = down });
}
static void release_keys(void)
{
    while (npressed) { npressed--; send_key(pressed[npressed].keysym, pressed[npressed].keycode, 0); }
}

/* The right Alt is AltGr on every layout but the American one. */
static int has_altgr(void)
{
    char path[512], line[64];
    int us = 1;
    snprintf(path, sizeof path, "%s/.config/input", getenv("HOME") ? getenv("HOME") : "");
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof line, f)) if (strncmp(line, "layout=", 7) == 0) us = strncmp(line + 7, "us", 2) == 0;
    if (f) fclose(f);
    return !us;
}

static void key(const MgfEvent *ev)
{
    static int dead;                    /* an accent waits for its letter */
    int at = -1;
    for (int i = 0; i < npressed; i++)
        if (pressed[i].scancode == ev->scancode && pressed[i].extended == ev->extended) at = i;
    if (!ev->pressed) {
        if (at < 0) return;
        send_key(pressed[at].keysym, pressed[at].keycode, 0);
        pressed[at] = pressed[--npressed];
        return;
    }
    if (at >= 0) { send_key(pressed[at].keysym, pressed[at].keycode, 1); return; }      /* a repeat */
    uint32_t code = ev->scancode | (ev->extended ? 0x80 : 0), sym = 0;
    if (ev->ch >= 0x20 && ev->ch != 0x7F) sym = key_of_char(ev->ch);
    else if (!(sym = key_special(ev->scancode, ev->extended)) && ev->ch >= 1 && ev->ch <= 26)
        sym = 'a' + ev->ch - 1;         /* Ctrl+letter */
    if (sym == 0xFFEA && has_altgr()) sym = 0xFE03;
    if (!sym) { dead = 1; return; }     /* a dead key: what it makes comes with the next */
    if (dead && ev->ch) { code = 0; dead = 0; }         /* the letter's place alone is not it */
    if (npressed < 32) pressed[npressed++] = (struct pressed){ ev->scancode, ev->extended, sym, code };
    send_key(sym, code, 1);
}

static void send_pointer(int x, int y, int mask)
{
    if (opt.view_only || !cur) return;
    put_out(cur, (struct out){ .kind = OUT_POINTER, .x = x, .y = y, .down = mask });
    last_x = x;
    last_y = y;
}

static void check_clipboard(void)
{
    char text[CLIP_MAX + 1];
    if (opt.view_only || !cur) return;
    pthread_mutex_lock(&clip_lock);
    int n = clip_get(text), fresh = n > 0 && strcmp(text, clip_last) != 0;
    if (fresh) strcpy(clip_last, text);
    pthread_mutex_unlock(&clip_lock);
    if (fresh) put_out(cur, (struct out){ .kind = OUT_CLIP, .text = strdup(text) });
}

static int view_event(MgfWidget *w, const MgfEvent *ev)
{
    static int mouse[2];
    MgfRect g = mgf_geometry(w);
    switch (ev->type) {
    case MGF_EV_KEY:
        if (ev->scancode == 0x42 && !ev->extended && !(ev->mods & (MGF_MOD_SHIFT | MGF_MOD_CTRL | MGF_MOD_ALT))) {
            if (ev->pressed) { release_keys(); mgf_menu_popup(menu, w, 8, 8); }
            return 1;                   /* F8: the menu, which can send an F8 */
        }
        key(ev);
        return 1;
    case MGF_EV_FOCUS_IN: return 1;     /* (the window's: gfx_handle_message) */
    case MGF_EV_FOCUS_OUT: release_keys(); return 1;
    case MGF_EV_PRESS: case MGF_EV_RELEASE: case MGF_EV_MOVE: case MGF_EV_WHEEL: {
        struct place was = place_of(g.w, g.h);
        mouse[0] = ev->x;
        mouse[1] = ev->y;
        mgf_set_user(w, mouse);
        struct place p = place_of(g.w, g.h);
        if (p.x != was.x || p.y != was.y) mgf_update(w);
        if (ev->type == MGF_EV_PRESS) mgf_set_focus(w);
        if (!shown_w) return 1;
        /* (dividing rounds towards 0: only from 0 on) */
        int x = ev->x < p.x ? 0 : (int)((int64_t)(ev->x - p.x) * shown_w / p.w);
        int y = ev->y < p.y ? 0 : (int)((int64_t)(ev->y - p.y) * shown_h / p.h);
        if (x >= shown_w) x = shown_w - 1;
        if (y >= shown_h) y = shown_h - 1;
        int b = (ev->buttons & 1 ? 1 : 0) | (ev->buttons & 2 ? 4 : 0) | (ev->buttons & 4 ? 2 : 0);
        for (int n = abs(ev->type == MGF_EV_WHEEL ? ev->wheel : 0); n > 0; n--) {
            send_pointer(x, y, b | (ev->wheel > 0 ? 16 : 8));
            send_pointer(x, y, b);
        }
        if (b != buttons || x != last_x || y != last_y) send_pointer(x, y, b);
        buttons = b;
        return 1;
    }
    default: return 0;
    }
}

static void view_hint(MgfWidget *w, int *width, int *height)
{
    *width = shown_w ? shown_w : 640;
    *height = shown_h ? shown_h : 400;
}

static const MgfClass view_class = { "vncview", 0, NULL, NULL, view_paint, view_event, view_hint, NULL, NULL };

/* MGF tells a widget when the focus moves within its window, not when the
   whole window gets or loses the keyboard. That matters here: a key held
   just then is let go somewhere else, and would stay down on the server. So
   this program's gfx_handle_message comes before libgfx's (the program's
   symbols are found first: docs/shared_libraries.md), and looks on. */
typedef int (*handle_message_fn)(struct gfx_window *, int64_t, const struct rat_message *, struct gfx_event *);
static handle_message_fn libgfx_handle_message;

int gfx_handle_message(struct gfx_window *w, int64_t from, const struct rat_message *msg, struct gfx_event *ev)
{
    int r = libgfx_handle_message(w, from, msg, ev);
    if (r == GFX_MSG_EVENT && ev->type == WIN_EVENT_FOCUS) {
        if (!ev->focused) release_keys();
        else check_clipboard();
    }
    return r;
}
static int watch_focus(void)
{
    void *lib = dlopen("libgfx.so.2", RTLD_NOW);
    libgfx_handle_message = lib ? (handle_message_fn)dlsym(lib, "gfx_handle_message") : NULL;
    return libgfx_handle_message && libgfx_handle_message != gfx_handle_message;
}

/* ---- The menu (F8) --------------------------------------------------------------------- */

static void tap(const uint32_t (*k)[2], int n)          /* keysym, keycode */
{
    for (int i = 0; i < n; i++) send_key(k[i][0], k[i][1], 1);
    for (int i = n - 1; i >= 0; i--) send_key(k[i][0], k[i][1], 0);
}
static void on_ctrl_alt_del(MgfMenuItem *i, void *d) { static const uint32_t k[][2] = { { 0xFFE3, 0x1D }, { 0xFFE9, 0x38 }, { 0xFFFF, 0xD3 } }; tap(k, 3); }
static void on_alt_tab(MgfMenuItem *i, void *d) { static const uint32_t k[][2] = { { 0xFFE9, 0x38 }, { 0xFF09, 0x0F } }; tap(k, 2); }
static void on_super(MgfMenuItem *i, void *d) { static const uint32_t k[][2] = { { 0xFFEB, 0xDB } }; tap(k, 1); }
static void on_print(MgfMenuItem *i, void *d) { static const uint32_t k[][2] = { { 0xFF61, 0xB7 } }; tap(k, 1); }
static void on_f8(MgfMenuItem *i, void *d) { static const uint32_t k[][2] = { { 0xFFC5, 0x42 } }; tap(k, 1); }
static void on_actual(MgfMenuItem *i, void *d) { opt.actual_size = mgf_menu_item_checked(i); mgf_update(view); }
static void on_refresh(MgfMenuItem *i, void *d) { if (cur) put_out(cur, (struct out){ .kind = OUT_REFRESH }); }
static int leaving;
static void on_disconnect(MgfMenuItem *i, void *d) { leaving = 1; }

static void make_menu(void)
{
    menu = mgf_menu_new();
    mgf_menu_add(menu, "Send Ctrl+Alt+Del", NULL, on_ctrl_alt_del, NULL);
    mgf_menu_add(menu, "Send Alt+Tab", NULL, on_alt_tab, NULL);
    mgf_menu_add(menu, "Send the Super key", NULL, on_super, NULL);
    mgf_menu_add(menu, "Send Print Screen", NULL, on_print, NULL);
    mgf_menu_add(menu, "Send F8", NULL, on_f8, NULL);
    mgf_menu_add_separator(menu);
    item_actual = mgf_menu_add(menu, "Actual size", NULL, on_actual, NULL);
    mgf_menu_item_set_checkable(item_actual, 1);
    mgf_menu_item_set_checked(item_actual, opt.actual_size);
    mgf_menu_add(menu, "Refresh", NULL, on_refresh, NULL);
    mgf_menu_add_separator(menu);
    mgf_menu_add(menu, "Disconnect", NULL, on_disconnect, NULL);
}

/* ---- Where to: the form, and the servers used before ------------------------------------- */

static struct { char server[256], key[256]; } recent[RECENT_MAX];    /* key: SSH's, or "" */
static int nrecent;

static const char *recent_path(int make)
{
    static char path[600];
    const char *home = getenv("HOME") ? getenv("HOME") : "/tmp";
    snprintf(path, sizeof path, "%s/.config", home);
    if (make) mkdir(path, 0755);
    snprintf(path, sizeof path, "%s/.config/vncview", home);
    if (make) mkdir(path, 0700);
    snprintf(path, sizeof path, "%s/.config/vncview/recent", home);
    return path;
}
static void load_recent(void)
{
    char line[600];
    FILE *f = fopen(recent_path(0), "r");
    while (f && nrecent < RECENT_MAX && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *key = strchr(line, '\t');         /* server, tab, key */
        if (key) *key++ = '\0';
        if (!line[0]) continue;
        snprintf(recent[nrecent].server, sizeof recent[0].server, "%.255s", line);
        snprintf(recent[nrecent++].key, sizeof recent[0].key, "%.255s", key ? key : "");
    }
    if (f) fclose(f);
}
static void save_recent(const char *server, const char *key)
{
    int i = 0;
    while (i < nrecent && strcmp(recent[i].server, server) != 0) i++;
    if (i == nrecent) { if (nrecent < RECENT_MAX) nrecent++; else i--; }
    memmove(&recent[1], &recent[0], i * sizeof recent[0]);
    snprintf(recent[0].server, sizeof recent[0].server, "%s", server);
    snprintf(recent[0].key, sizeof recent[0].key, "%s", key);
    FILE *f = fopen(recent_path(1), "w");
    if (!f) return;
    for (i = 0; i < nrecent; i++) fprintf(f, "%s%s%s\n", recent[i].server, recent[i].key[0] ? "\t" : "", recent[i].key);
    fclose(f);
}

/* A name that dbclient takes as nothing else: it has options, lists of hosts
   ("a,b") and other signs of its own. */
static int plain_name(const char *s)
{
    if (!*s || *s == '-') return 0;
    for (; *s; s++)
        if (!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-", *s)) return 0;
    return 1;
}

/* host, host:1 (display 1: port 5901), host:5901 or host::5901. With SSH,
   user@ before it, and /port after host if its SSH is not on 22. 0, or -1. */
static int parse_server(const char *text, struct server *to)
{
    char *end;
    while (*text == ' ') text++;
    to->user[0] = '\0';
    to->ssh_port = 22;
    size_t n = strcspn(text, "@: ");
    if (text[n] == '@') {
        if (!n || n >= sizeof to->user) return -1;
        memcpy(to->user, text, n);
        to->user[n] = '\0';
        text += n + 1;
    }
    n = strcspn(text, to->user[0] ? "/: " : ": ");
    if (!n || n >= sizeof to->host) return -1;
    memcpy(to->host, text, n);
    to->host[n] = '\0';
    to->port = 5900;
    text += n;
    if (to->user[0] && (!plain_name(to->user) || !plain_name(to->host))) return -1;
    if (*text == '/') {
        long p = strtol(++text, &end, 10);
        if (end == text || p < 1 || p > 65535) return -1;
        to->ssh_port = p;
        text = end;
    }
    if (*text == ':') {
        int exact = text[1] == ':';
        text += 1 + exact;
        long p = strtol(text, &end, 10);
        if (end == text || p < 0 || p > 65535) return -1;
        to->port = !exact && p < 100 ? 5900 + p : p;
        if (to->port == 0) return -1;
        text = end;
    }
    while (*text == ' ') text++;
    return *text ? -1 : 0;
}

static int answer;                      /* -1 while a form is open */
static void on_ok(MgfWidget *w, void *d) { answer = 1; }
static void on_cancel(MgfWidget *w, void *d) { answer = 0; }
static void on_close(MgfWidget *w, void *d) { mgf_cancel(w); answer = 0; }
static MgfWidget *edit_server, *edit_key;
static void on_recent(MgfWidget *w, void *d)
{
    int i = mgf_combo_current(w);
    if (i < 0 || i >= nrecent) return;
    mgf_set_text(edit_server, recent[i].server);
    if (recent[i].key[0]) mgf_set_text(edit_key, recent[i].key);
}
static void on_browse(MgfWidget *w, void *d)
{
    char start[512], path[512];
    snprintf(start, sizeof start, "%s/.ssh", getenv("HOME") ? getenv("HOME") : "");
    if (mgf_open_file(d, NULL, start, path, sizeof path) == 0 && strlen(path) < sizeof recent[0].key)
        mgf_set_text(edit_key, path);
}

/* A form's window, open until OK or Cancel. */
static MgfWidget *form_window(const char *title, int width, int height)
{
    MgfWidget *f = mgf_window(title, width, height, MGF_DIALOG);
    if (!f) { fprintf(stderr, "vncview: cannot open a window\n"); exit(1); }
    mgf_on(f, MGF_CLOSE, on_close, NULL);
    answer = -1;
    return f;
}
static MgfWidget *form_buttons(MgfWidget *col, const char *ok)     /* -> Cancel */
{
    MgfWidget *row = mgf_hbox(col);
    mgf_spacer(row);
    MgfWidget *b = mgf_button(row, ok);
    mgf_button_set_default(b, 1);
    mgf_on(b, MGF_CLICKED, on_ok, NULL);
    b = mgf_button(row, "Cancel");
    mgf_button_set_cancel(b, 1);
    mgf_on(b, MGF_CLICKED, on_cancel, NULL);
    return b;
}
static int form_run(void)
{
    while (answer < 0) if (mgf_process(-1)) answer = 0;
    return answer;
}

/* What went wrong, in a window: not mgf_message's, which is another program
   and fails without a word where that is missing. */
static void say(const char *first, const char *text)
{
    int more = strlen(text) > 150;
    MgfWidget *f = form_window("VNC viewer", more ? 520 : 440, more ? 250 : 160), *col = mgf_vbox(f);
    mgf_label_set_wrap(mgf_label(col, first), 1);       /* (wrapped: an & is an &) */
    mgf_label_set_wrap(mgf_label(col, text), more ? 8 : 3);
    mgf_spacer(col);
    MgfWidget *row = mgf_hbox(col);
    mgf_spacer(row);
    MgfWidget *b = mgf_button(row, "&OK");
    mgf_button_set_default(b, 1);
    mgf_button_set_cancel(b, 1);
    mgf_on(b, MGF_CLICKED, on_ok, NULL);
    form_run();
    mgf_close(f);
}

static int ask_server(char *server, size_t size, struct server *to)
{
    char why[ERROR_MAX];
    MgfWidget *f = form_window("VNC viewer", 440, nrecent ? 205 : 175), *col = mgf_vbox(f);
    MgfWidget *form = mgf_form(col);
    edit_server = mgf_lineedit(form, server);
    mgf_lineedit_set_placeholder(edit_server, "host, host:1, or user@host through SSH");
    mgf_form_row(form, "&Server", edit_server);
    mgf_on(edit_server, MGF_ACTIVATED, on_ok, NULL);
    MgfWidget *row = mgf_hbox(form);
    edit_key = mgf_lineedit(row, to->key);
    mgf_set_stretch(edit_key, 1);
    mgf_on(edit_key, MGF_ACTIVATED, on_ok, NULL);
    mgf_on(mgf_button(row, "&Browse..."), MGF_CLICKED, on_browse, f);
    mgf_form_row(form, "SSH &key", row);
    if (nrecent) {
        MgfWidget *box = mgf_combobox(form);
        for (int i = 0; i < nrecent; i++) mgf_combo_add(box, recent[i].server);
        mgf_form_row(form, "&Used before", box);
        mgf_on(box, MGF_CHANGED, on_recent, NULL);
        if (!server[0]) {
            mgf_set_text(edit_server, recent[0].server);
            if (recent[0].key[0]) mgf_set_text(edit_key, recent[0].key);
        }
    }
    MgfWidget *watch = mgf_checkbox(col, "Only &watch: send no keys or clicks", opt.view_only);
    mgf_spacer(col);
    form_buttons(col, "&Connect");
    mgf_set_focus(edit_server);
    int ok;
    while ((ok = form_run())) {
        snprintf(server, size, "%s", mgf_text(edit_server));
        snprintf(to->key, sizeof to->key, "%s", mgf_text(edit_key));
        if (parse_server(server, to) != 0)
            say("That is not a server's name.", "Type a name or an address, such as 10.0.2.15, box:1 or box::5901. "
                "With a user, jack@box:1, the connection goes through SSH.");
        else if (to->user[0] && ssh_key_problem(to->key, why, sizeof why)) say("The SSH key:", why);
        else break;
        answer = -1;
    }
    opt.view_only = mgf_checked(watch);
    mgf_close(f);
    return ok;
}

/* A server that this user has not connected to before. 1: go on. */
static int ask_host_key(const struct server *to, const char *key)
{
    char text[600];
    MgfWidget *f = form_window("New SSH server", 520, 190), *col = mgf_vbox(f);
    snprintf(text, sizeof text, "%s is not known here yet. Its SSH key's fingerprint is:", to->host);
    mgf_label_set_wrap(mgf_label(col, text), 2);
    mgf_label_set_wrap(mgf_label(col, key), 2);
    mgf_label_set_wrap(mgf_label(col, "If that is the server's own key, trust it from now on? "
                                      "It is then kept in ~/.ssh/known_hosts."), 2);
    mgf_spacer(col);
    MgfWidget *no = form_buttons(col, "&Trust it");
    mgf_button_set_default(no, 1);      /* a stray Enter trusts nobody */
    mgf_set_focus(no);
    int ok = form_run();
    mgf_close(f);
    return ok;
}

static char *ask_password(const char *server)
{
    char text[340];
    MgfWidget *f = form_window("Password", 360, 130), *col = mgf_vbox(f);
    snprintf(text, sizeof text, "The VNC password for %s:", server);
    mgf_label(col, text);
    MgfWidget *edit = mgf_lineedit(col, "");
    mgf_lineedit_set_password(edit, 1);
    mgf_on(edit, MGF_ACTIVATED, on_ok, NULL);
    mgf_spacer(col);
    form_buttons(col, "&OK");
    mgf_set_focus(edit);
    char *p = form_run() ? strdup(mgf_text(edit)) : NULL;
    mgf_close(f);
    return p;
}

/* ---- One connection, from the main thread's side -------------------------------------------- */

static void on_win_close(MgfWidget *w, void *d) { mgf_cancel(w); leaving = 1; }

static void open_view(const char *server)
{
    int sw = 1024, sh = 768;
    gfx_screen_size(&sw, &sh);
    int w = shown_w, h = shown_h, maxw = sw - 16, maxh = sh - 72;       /* its frame, the strip */
    if (w > maxw) { h = (int64_t)h * maxw / w; w = maxw; }
    if (h > maxh) { w = (int64_t)w * maxh / h; h = maxh; }
    if (w < 160) w = 160;
    if (h < 120) h = 120;
    char title[200];                    /* (the display server shows 31 bytes) */
    if (snprintf(title, sizeof title, "%.120s (F8: menu)", server) > 31) snprintf(title, sizeof title, "%.120s", server);
    win = mgf_window(title, w, h, MGF_RESIZABLE);
    if (!win) { fprintf(stderr, "vncview: cannot open a window\n"); exit(1); }
    mgf_on(win, MGF_CLOSE, on_win_close, NULL);
    MgfWidget *col = mgf_vbox(win);
    mgf_set_margins(col, 0);
    view = mgf_widget_new(col, &view_class);
    mgf_set_flags(view, MGF_FOCUSABLE, 1);
    mgf_set_stretch(view, 1);
    mgf_set_size_hint(view, 1, 1);
    mgf_set_focus(view);
}

/* A change of the picture: what of the widget shows it. */
static void repaint(int x0, int y0, int x1, int y1)
{
    MgfRect g = mgf_geometry(view);
    struct place p = place_of(g.w, g.h);
    int ax = p.x + (int)((int64_t)x0 * p.w / shown_w) - 1, ay = p.y + (int)((int64_t)y0 * p.h / shown_h) - 1;
    int bx = p.x + (int)((int64_t)x1 * p.w / shown_w) + 2, by = p.y + (int)((int64_t)y1 * p.h / shown_h) + 2;
    if (ax < 0) ax = 0;
    if (ay < 0) ay = 0;
    if (bx > g.w) bx = g.w;
    if (by > g.h) by = g.h;
    if (bx > ax && by > ay) mgf_update_rect(view, ax, ay, bx - ax, by - ay);
}

/* 0: the user is done; -1: it failed or ended (the user has seen why), or
   the server is not to be trusted: the form again. */
static int run_session(const char *server, const struct server *to, char error[ERROR_MAX])
{
    struct session *s = calloc(1, sizeof *s);
    pthread_mutexattr_t a;
    pthread_t t;
    if (!s) { snprintf(error, ERROR_MAX, "Not enough memory."); return -1; }
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&s->send, &a);
    pthread_mutex_init(&s->lock, NULL);
    pthread_mutex_init(&s->picture, NULL);
    pthread_cond_init(&s->changed, NULL);
    s->to = *to;
    s->users = 2;
    if (pthread_create(&t, NULL, reader, s) != 0) { free(s); snprintf(error, ERROR_MAX, "Cannot start a thread."); return -1; }
    pthread_detach(t);

    char text[300];
    MgfWidget *waiting = form_window("VNC viewer", 360, 100), *col = mgf_vbox(waiting);
    snprintf(text, sizeof text, "Connecting to %.250s...", server);
    mgf_label(col, text);
    mgf_spacer(col);
    MgfWidget *row = mgf_hbox(col);
    mgf_spacer(row);
    MgfWidget *cancel = mgf_button(row, "Cancel");
    mgf_button_set_cancel(cancel, 1);
    mgf_on(cancel, MGF_CLICKED, on_cancel, NULL);

    int result = -1, again = 0;
    leaving = 0;
    cur = s;
    npressed = 0;
    buttons = 0;
    last_x = last_y = -1;
    for (;;) {
        if (mgf_process(-1)) leaving = 1;
        if (leaving || (waiting && answer == 0)) { result = 0; break; }
        pthread_mutex_lock(&s->lock);
        s->woken = 0;
        enum state state = s->state;
        int resized = s->resized, x0 = s->dx0, y0 = s->dy0, x1 = s->dx1, y1 = s->dy1;
        if (state == RUNNING) {
            s->resized = 0;
            s->dx0 = s->dx1 = 0;
            if (resized) { shown_w = s->width; shown_h = s->height; }
        }
        if (state == ENDED) memcpy(error, s->error, ERROR_MAX);
        pthread_mutex_unlock(&s->lock);
        if (state == ENDED) break;
        if (state == ASKING) {
            char *p = ask_password(server);
            answer = -1;                /* the waiting window's again */
            if (!p) { result = 0; break; }
            pthread_mutex_lock(&s->lock);
            s->password = p;
            s->answered = 1;
            pthread_cond_broadcast(&s->changed);
            pthread_mutex_unlock(&s->lock);
        }
        if (state == ASKING_KEY) {
            char key[sizeof s->host_key];
            pthread_mutex_lock(&s->lock);
            memcpy(key, s->host_key, sizeof key);
            pthread_mutex_unlock(&s->lock);
            int ok = ask_host_key(to, key);
            answer = -1;
            if (!ok) { result = 0; again = 1; break; }
            pthread_mutex_lock(&s->lock);
            s->trusted = 1;
            pthread_cond_broadcast(&s->changed);
            pthread_mutex_unlock(&s->lock);
        }
        if (state != RUNNING) continue;
        if (waiting) {
            save_recent(server, to->user[0] ? to->key : "");
            open_view(server);
            mgf_close(waiting);
            waiting = NULL;
            check_clipboard();
        } else if (resized) mgf_update(view);
        if (x1 > x0) repaint(x0, y0, x1, y1);
    }
    release_keys();
    /* For the writer: no key stays down there. (dbclient looks at its pipe
       every 20 ms.) */
    if (result == 0) usleep(to->user[0] ? 150000 : 50000);
    pthread_mutex_lock(&s->lock);
    s->quit = 1;
    pthread_cond_broadcast(&s->changed);
    pthread_mutex_unlock(&s->lock);
    end_ssh(s);
    cur = NULL;
    if (waiting) mgf_close(waiting);
    if (win) mgf_close(win);
    if (result != 0) {
        snprintf(text, sizeof text, win ? "The connection to %.200s ended:" : "Cannot connect to %.200s:", server);
        fprintf(stderr, "vncview: %s %s\n", text, error);
        say(text, error);
    }
    win = view = NULL;
    shown_w = shown_h = 0;
    release(s);
    return again ? -1 : result;
}

static int usage(int status)
{
    fprintf(status ? stderr : stdout,
            "usage: vncview [options] [[user@]host[:display] | [user@]host::port]\n"
            "With user@ the connection goes through SSH, which must be on port 22 there,\n"
            "or say where: user@host/2222:1. host is then where the VNC server runs.\n"
            "  --view-only      watch: send no keys, clicks or clipboard\n"
            "  --actual-size    do not scale the picture to the window\n"
            "  --passwd FILE    a file made by vncpasswd, instead of asking\n"
            "  --key FILE       the private key for SSH, Dropbear's (default %s)\n"
            "  --encodings LIST how to send the picture, the best first; by default\n"
            "                   \"%s\"\n"
            "F8 in the window opens its menu.\n", SSH_KEY, ENCODINGS);
    return status;
}

int main(int argc, char **argv)
{
    char server[256] = "", error[ERROR_MAX];
    struct server to = { 0 };
    int given = 0, fd;
    opt.key = SSH_KEY;
    opt.encodings = ENCODINGS;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--view-only") == 0) opt.view_only = 1;
        else if (strcmp(argv[i], "--actual-size") == 0) opt.actual_size = 1;
        else if (strcmp(argv[i], "--passwd") == 0 && i + 1 < argc) opt.passwd = argv[++i];
        else if (strcmp(argv[i], "--key") == 0 && i + 1 < argc) opt.key = argv[++i];
        else if (strcmp(argv[i], "--encodings") == 0 && i + 1 < argc) opt.encodings = argv[++i];
        else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) return usage(0);
        else if (argv[i][0] != '-' && !given) { snprintf(server, sizeof server, "%s", argv[i]); given = 1; }
        else return usage(2);
    }
    if (given && parse_server(server, &to) != 0) {
        fprintf(stderr, "vncview: not a server: %s\n", server);
        return 2;
    }
    if (strlen(opt.key) >= sizeof to.key) return usage(2);
    strcpy(to.key, opt.key);
    if (given && to.user[0] && ssh_key_problem(to.key, error, sizeof error)) {
        fprintf(stderr, "vncview: %s\n", error);
        return 2;
    }
    /* 0, 1 and 2 are in use, so that no pipe to dbclient gets them. */
    while ((fd = open("/dev/null", O_RDWR)) >= 0 && fd < 3) { }
    if (fd >= 0) close(fd);
    signal(SIGPIPE, SIG_IGN);
    rfbClientLog = lib_log;
    rfbClientErr = lib_log;
    if (!watch_focus()) { fprintf(stderr, "vncview: libgfx.so: %s\n", dlerror()); return 1; }
    mgf_init(argc, argv);
    load_recent();
    make_menu();
    for (;;) {
        if (!given && !ask_server(server, sizeof server, &to)) return 0;
        given = 0;
        if (run_session(server, &to, error) == 0) return 0;
    }
}
