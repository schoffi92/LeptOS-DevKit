/*
 * vncd - a VNC server for LeptOS's screen: other computers see it and use
 * its keyboard, mouse and clipboard, with any VNC viewer. A service, run by
 * svcd as root (feeding input takes root).
 *
 * LibVNCServer does VNC, with a listening thread and two threads for each
 * viewer. The main thread is libdaemon's loop, and all the rest:
 *
 *   the picture    the display server copies the screen into shared memory
 *                  (WIN_SHOT); tiles that differ from what LibVNCServer has
 *                  are copied to it and marked. Only while a viewer is
 *                  logged in, 30 times a second at most, 10 when nothing moves
 *   the clipboard  asked for twice a second (clipd tells nobody of changes)
 *   the session    whose it is, for the keyboard's layout
 *
 * Keys and the pointer arrive in the viewers' threads and go straight to
 * inputd and the display server.
 */
#include <arpa/inet.h>
#include <pthread.h>
#include <pwd.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <rfb/rfb.h>
#include <rfb/default8x16.h>
#include <ldaemon.h>
#include <rat/input.h>

#include "keys.h"
#include "passwd.h"
#include "sys.h"

const size_t posix_stack_size = 512 * 1024;     /* the main thread's */

#define MAX_VIEWERS  8          /* logged in at once: 2 threads and a socket each */
#define MAX_LOGINS   4          /* connections that have not logged in yet */
#define LOGIN_MS     30000      /* ... and how long they have for it */
#define BAN_TRIES    5          /* wrong passwords from one address ... */
#define BAN_MS       600000     /* ... within this time: refused for as long */
#define FRAME_MS     33
#define IDLE_MS      100
#define TILE         64

static struct {
    int port, localhost, no_password, view_only, clipboard;
    const char *passwd;
} opt = { .port = 5900, .clipboard = 1, .passwd = PASSWD_FILE };

static rfbScreenInfoPtr screen;

static uint64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* ---- Keyboard and mouse -------------------------------------------------- */

static pthread_mutex_t input_lock = PTHREAD_MUTEX_INITIALIZER;
static char layout[8] = "us";           /* the session's (session_tick) */
static int left_handed;
static volatile uint64_t last_input;

/* The keys that viewers hold down. A release says a keysym, but means the
   key that its press pressed: Shift may have changed in between. */
static struct held {
    rfbClientPtr by;
    uint32_t keysym;
    uint8_t scancode, extended;
} held[32];
static int nheld;

static int is_held(int scancode, int extended)
{
    for (int i = 0; i < nheld; i++)
        if (held[i].scancode == scancode && held[i].extended == extended) return 1;
    return 0;
}
static void hold(rfbClientPtr cl, uint32_t keysym, int scancode, int extended)
{
    if (nheld == 32) return;
    int already = is_held(scancode, extended);          /* by another viewer */
    held[nheld++] = (struct held){ cl, keysym, scancode, extended };
    if (!already) feed_key(scancode, extended, 1);
}
static void let_go(int i)
{
    struct held h = held[i];
    held[i] = held[--nheld];
    if (!is_held(h.scancode, h.extended)) feed_key(h.scancode, h.extended, 0);
}

#define SC_LSHIFT 0x2A
#define SC_RSHIFT 0x36
#define SC_CTRL   0x1D
#define SC_ALT    0x38          /* extended: AltGr */
#define SC_SUPER  0x5B

/* Press and release a key with just these modifiers, whatever is held. */
static void tap_with(const struct stroke *s)
{
    static const uint8_t mods[][2] = {
        { SC_LSHIFT, 0 }, { SC_RSHIFT, 0 }, { SC_ALT, 1 }, { SC_CTRL, 0 }, { SC_CTRL, 1 }, { SC_ALT, 0 },
    };
    int up[6], shift = 0, altgr = 0;
    for (int i = 0; i < 6; i++) {
        up[i] = is_held(mods[i][0], mods[i][1]);
        if (up[i] && i < 2 && (s->level & KEY_SHIFT)) { up[i] = 0; shift = 1; }
        if (up[i] && i == 2 && (s->level & KEY_ALTGR)) { up[i] = 0; altgr = 1; }
        if (up[i]) feed_key(mods[i][0], mods[i][1], 0);
    }
    if ((s->level & KEY_SHIFT) && !shift) feed_key(SC_LSHIFT, 0, 1);
    if ((s->level & KEY_ALTGR) && !altgr) feed_key(SC_ALT, 1, 1);
    feed_key(s->scancode, s->extended, 1);
    feed_key(s->scancode, s->extended, 0);
    if ((s->level & KEY_ALTGR) && !altgr) feed_key(SC_ALT, 1, 0);
    if ((s->level & KEY_SHIFT) && !shift) feed_key(SC_LSHIFT, 0, 0);
    for (int i = 0; i < 6; i++) if (up[i]) feed_key(mods[i][0], mods[i][1], 1);
}

/* keycode: the key's place on the viewer's keyboard (QEMU's extension: a
   set-1 scancode, 0x80 added for an extended key), 0 if it did not say. */
static void key_event(rfbClientPtr cl, int down, uint32_t keysym, uint32_t keycode)
{
    if (keysym == 0xFFE5 || keysym == 0xFF7F) return;   /* Caps Lock, Num Lock: the
                                   characters that come have them in already */
    last_input = now_ms();
    pthread_mutex_lock(&input_lock);
    int code = keycode & 0x7F, ext = (keycode & 0x80) != 0;
    if (keycode == 0x54) { code = 0x37; ext = 1; }      /* Alt+PrtSc's own code */
    struct stroke s[2];
    int n = keysym ? key_strokes(layout, keysym, s) : 0;
    /* What the layout has no key for: the same place on the keyboard. */
    if (!n && code && code < 0x60) { s[0] = (struct stroke){ code, ext, KEY_ANY }; n = 1; }

    int at = -1;
    for (int i = 0; i < nheld; i++)
        if (held[i].by == cl && held[i].keysym == keysym && (keysym || held[i].scancode == code)) at = i;
    if (!down) {
        /* A viewer that let go of Shift first says "a", having pressed "A". */
        for (int i = 0; at < 0 && n == 1 && i < nheld; i++)
            if (held[i].by == cl && held[i].scancode == s[0].scancode && held[i].extended == s[0].extended) at = i;
        if (at >= 0) let_go(at);
    } else if (at >= 0) {
        /* The viewer's repeat of a held key: inputd repeats it itself. */
    } else if (n == 2) {
        tap_with(&s[0]);
        tap_with(&s[1]);
    } else if (n == 1) {
        int shift = is_held(SC_LSHIFT, 0) || is_held(SC_RSHIFT, 0), altgr = is_held(SC_ALT, 1);
        int ctrl = is_held(SC_CTRL, 0) || is_held(SC_CTRL, 1), alt = is_held(SC_ALT, 0);
        int have = (shift ? KEY_SHIFT : 0) | (altgr ? KEY_ALTGR : 0);
        /* A shortcut (Ctrl+C) is its key with what is held; but Ctrl+Alt
           with a character that needs AltGr is a PC's AltGr. */
        int shortcut = (ctrl || alt || is_held(SC_SUPER, 1)) &&
                       !(s[0].level != KEY_ANY && (s[0].level & KEY_ALTGR) && ((ctrl && alt) || altgr));
        if (s[0].level == KEY_ANY || shortcut || (have == s[0].level && !ctrl && !alt))
            hold(cl, keysym, s[0].scancode, s[0].extended);
        else
            tap_with(&s[0]);            /* the viewer's repeats tap again */
    }
    pthread_mutex_unlock(&input_lock);
}
static void on_key(rfbBool down, rfbKeySym keysym, rfbClientPtr cl) { key_event(cl, down, keysym, 0); }

static void release_all(rfbClientPtr cl)
{
    pthread_mutex_lock(&input_lock);
    for (int i = nheld - 1; i >= 0; i--) if (held[i].by == cl) let_go(i);
    pthread_mutex_unlock(&input_lock);
}

static rfbClientPtr button_client;
static int buttons_now;                 /* INPUT_BUTTON_*, as fed */

static void on_pointer(int mask, int x, int y, rfbClientPtr cl)
{
    static int last_x = -1, last_y = -1, last_mask;
    last_input = now_ms();
    pthread_mutex_lock(&input_lock);
    if (x != last_x || y != last_y) {
        feed_pointer(x, y, screen->width, screen->height);
        last_x = x;
        last_y = y;
    }
    /* VNC: 1 left, 2 middle, 4 right, then a press for each wheel notch: 8
       up, 16 down. The session may have the first two swapped, and swaps
       what it gets: the viewer's left button is to stay the left. */
    int left = left_handed ? INPUT_BUTTON_RIGHT : INPUT_BUTTON_LEFT;
    int right = left_handed ? INPUT_BUTTON_LEFT : INPUT_BUTTON_RIGHT;
    int buttons = (mask & 1 ? left : 0) | (mask & 2 ? INPUT_BUTTON_MIDDLE : 0) | (mask & 4 ? right : 0);
    int pressed = mask & ~last_mask;
    int wheel = (pressed & 16 ? 1 : 0) - (pressed & 8 ? 1 : 0);
    last_mask = mask;
    if (buttons != buttons_now || wheel) feed_buttons(buttons, wheel);
    buttons_now = buttons;
    button_client = buttons ? cl : NULL;
    pthread_mutex_unlock(&input_lock);
}

/* QEMU's extended key events, which say where the key is on the keyboard. */
static int qemu_encodings[] = { (int)rfbEncodingQemuExtendedKeyEvent, 0 };

static rfbBool qemu_enable(rfbClientPtr cl, void **data, int encoding)
{
    if (encoding != (int)rfbEncodingQemuExtendedKeyEvent) return FALSE;
    /* The answer: an update with one empty rectangle of this encoding. */
    struct { rfbFramebufferUpdateMsg m; rfbFramebufferUpdateRectHeader r; } a;
    char out[sz_rfbFramebufferUpdateMsg + sz_rfbFramebufferUpdateRectHeader];
    memset(&a, 0, sizeof a);
    a.m.type = rfbFramebufferUpdate;
    a.m.nRects = Swap16IfLE(1);
    a.r.encoding = Swap32IfLE(rfbEncodingQemuExtendedKeyEvent);
    memcpy(out, &a.m, sz_rfbFramebufferUpdateMsg);
    memcpy(out + sz_rfbFramebufferUpdateMsg, &a.r, sz_rfbFramebufferUpdateRectHeader);
    LOCK(cl->sendMutex);
    if (rfbWriteExact(cl, out, sizeof out) < 0) rfbCloseClient(cl);
    UNLOCK(cl->sendMutex);
    return TRUE;
}
static rfbBool qemu_message(rfbClientPtr cl, void *data, const rfbClientToServerMsg *msg)
{
    if (msg->type != rfbQemuEvent) return FALSE;
    rfbQemuExtendedKeyEventMsg m;
    if (rfbReadExact(cl, (char *)&m + 1, sz_rfbQemuExtendedKeyEventMsg - 1) <= 0) {
        rfbCloseClient(cl);
        return TRUE;
    }
    if (m.subtype != 0) rfbCloseClient(cl);             /* sound: never offered */
    else if (!cl->viewOnly)
        key_event(cl, Swap16IfLE(m.down) != 0, Swap32IfLE(m.keysym), Swap32IfLE(m.keycode));
    return TRUE;
}
static rfbProtocolExtension qemu = {
    .pseudoEncodings = qemu_encodings, .enablePseudoEncoding = qemu_enable, .handleMessage = qemu_message,
};

/* ---- The clipboard --------------------------------------------------------- */

static pthread_mutex_t clip_lock = PTHREAD_MUTEX_INITIALIZER;
static char clip_last[CLIP_MAX + 1];    /* what both sides know */
static int clip_known;

static void clip_from_viewer(const char *text, size_t len)
{
    char cut[CLIP_MAX + 1];
    size_t n = 0;
    /* What a program here can use: no NULs, no CRs. */
    for (size_t i = 0; i < len && n < CLIP_MAX + 1; i++)
        if (text[i] && text[i] != '\r') cut[n++] = text[i];
    n = utf8_cut(cut, n, CLIP_MAX);
    if (!n) return;
    pthread_mutex_lock(&clip_lock);
    if (clip_set(cut, n) == 0) {
        /* Not sent back: it may be only the start of what the viewer has. */
        memcpy(clip_last, cut, n);
        clip_last[n] = '\0';
        clip_known = 1;
    }
    pthread_mutex_unlock(&clip_lock);
}
static void on_cut_utf8(char *text, int len, rfbClientPtr cl)
{
    if (!cl->viewOnly && len > 0) clip_from_viewer(text, strnlen(text, len));
}
static void on_cut_latin1(char *text, int len, rfbClientPtr cl)
{
    char out[2 * (CLIP_MAX + 1)];
    size_t n = 0;
    if (cl->viewOnly) return;
    for (int i = 0; i < len && n < sizeof out - 1; i++) {
        unsigned char c = text[i];
        if (c >= 0x80) { out[n++] = 0xC0 | c >> 6; c = 0x80 | (c & 0x3F); }
        out[n++] = c;
    }
    clip_from_viewer(out, n);
}

static void clip_tick(int viewers)
{
    char text[CLIP_MAX + 1], latin1[CLIP_MAX + 1];
    pthread_mutex_lock(&clip_lock);
    int n = -1;
    if (!viewers) clip_known = 0;       /* the next viewer gets only what is new */
    else if ((n = clip_get(text)) >= 0) {
        int fresh = clip_known && n > 0 && strcmp(text, clip_last) != 0;
        strcpy(clip_last, text);
        clip_known = 1;
        if (!fresh) n = -1;
    }
    pthread_mutex_unlock(&clip_lock);
    if (n <= 0) return;
    int l = 0;                          /* for viewers without UTF-8 */
    for (int i = 0; i < n; i++) {
        unsigned char c = text[i];
        if (c < 0x80) latin1[l++] = c;
        else if ((c == 0xC2 || c == 0xC3) && i + 1 < n) latin1[l++] = (c << 6 & 0xC0) | (text[++i] & 0x3F);
        else if (c >= 0xC0) latin1[l++] = '?';
    }
    rfbSendServerCutTextUTF8(screen, text, n, latin1, l);
}

/* ---- Viewers ----------------------------------------------------------------- */

struct viewer { uint64_t since; int greeted; };

static pthread_mutex_t ban_lock = PTHREAD_MUTEX_INITIALIZER;
static struct ban { char host[16]; int tries; uint64_t last; } bans[64];

static struct ban *ban_of(const char *host, int make)
{
    struct ban *oldest = &bans[0];
    for (int i = 0; i < 64; i++) {
        if (strcmp(bans[i].host, host) == 0) return &bans[i];
        if (bans[i].last < oldest->last) oldest = &bans[i];
    }
    if (!make) return NULL;
    memset(oldest, 0, sizeof *oldest);
    snprintf(oldest->host, sizeof oldest->host, "%s", host);
    return oldest;
}
static int banned(const char *host)
{
    pthread_mutex_lock(&ban_lock);
    struct ban *b = ban_of(host, 0);
    int yes = b && b->tries >= BAN_TRIES && now_ms() - b->last < BAN_MS;
    pthread_mutex_unlock(&ban_lock);
    return yes;
}
static void note_login(const char *host, int ok)
{
    pthread_mutex_lock(&ban_lock);
    struct ban *b = ban_of(host, !ok);
    if (b) {
        uint64_t now = now_ms();
        if (ok || now - b->last >= BAN_MS) b->tries = 0;
        if (!ok && ++b->tries == BAN_TRIES)
            ldaemon_log("%s: %d wrong passwords: refused for %d minutes", host, BAN_TRIES, BAN_MS / 60000);
        b->last = now;
    }
    pthread_mutex_unlock(&ban_lock);
}

/* The answer to the challenge: the challenge, encrypted with the password. */
static int answers(const uint8_t *challenge, const char *password, const char *response)
{
    uint8_t want[CHALLENGESIZE];
    int diff = 0;
    memcpy(want, challenge, CHALLENGESIZE);
    rfbEncryptBytes(want, (char *)password);
    for (int i = 0; i < CHALLENGESIZE; i++) diff |= want[i] ^ (uint8_t)response[i];
    return diff == 0;
}

static rfbBool check_password(rfbClientPtr cl, const char *response, int len)
{
    static pthread_mutex_t des = PTHREAD_MUTEX_INITIALIZER;     /* its key is a global */
    char full[PASSWD_MAX + 1], view[PASSWD_MAX + 1];
    const char *why;
    int ok = 0;
    if (len != CHALLENGESIZE || banned(cl->host)) return FALSE;
    pthread_mutex_lock(&des);
    int n = passwd_load(opt.passwd, full, view, &why);          /* now: it may have changed */
    if (!n) ldaemon_log("%s: %s: nobody can log in", opt.passwd, why);
    else if (answers(cl->authChallenge, full, response)) ok = 1;
    else if (n == 2 && answers(cl->authChallenge, view, response)) { ok = 1; cl->viewOnly = TRUE; }
    memset(full, 0, sizeof full);
    memset(view, 0, sizeof view);
    pthread_mutex_unlock(&des);
    if (n) note_login(cl->host, ok);
    if (!ok) {
        ldaemon_log("%s: wrong password", cl->host);
        usleep(1000000);                /* only this connection's thread */
    }
    return ok;
}

static void count_clients(int *in, int *out)    /* logged in, and not yet */
{
    rfbClientIteratorPtr it = rfbGetClientIterator(screen);
    rfbClientPtr cl;
    *in = *out = 0;
    while ((cl = rfbClientIteratorNext(it))) {
        if (cl->state == RFB_NORMAL) ++*in;
        else if (cl->clientData) ++*out;
    }
    rfbReleaseClientIterator(it);
}

static void on_gone(rfbClientPtr cl)
{
    struct viewer *v = cl->clientData;
    release_all(cl);
    pthread_mutex_lock(&input_lock);
    if (button_client == cl) {
        feed_buttons(0, 0);
        buttons_now = 0;
        button_client = NULL;
    }
    pthread_mutex_unlock(&input_lock);
    if (v && v->greeted) ldaemon_log("%s: gone", cl->host);
    cl->clientData = NULL;
    free(v);
}
static enum rfbNewClientAction on_new(rfbClientPtr cl)
{
    int in, out;
    /* LeptOS's netd listens on every address, whichever we ask for: who is
       calling is what tells. */
    if (opt.localhost && strcmp(cl->host, "127.0.0.1") != 0) {
        ldaemon_log("%s: refused: only this machine may connect", cl->host);
        return RFB_CLIENT_REFUSE;
    }
    if (banned(cl->host)) return RFB_CLIENT_REFUSE;
    count_clients(&in, &out);
    if (in >= MAX_VIEWERS || out >= MAX_LOGINS) {
        ldaemon_log("%s: refused: %d viewers, %d logging in", cl->host, in, out);
        return RFB_CLIENT_REFUSE;
    }
    struct viewer *v = calloc(1, sizeof *v);
    if (!v) return RFB_CLIENT_REFUSE;
    v->since = now_ms();
    cl->clientData = v;
    cl->clientGoneHook = on_gone;
    cl->viewOnly = opt.view_only;
    return RFB_CLIENT_ACCEPT;
}

/* How many are logged in; the slow ones at the door are sent away. */
static int look_at_viewers(void)
{
    rfbClientIteratorPtr it = rfbGetClientIterator(screen);
    rfbClientPtr cl;
    int n = 0;
    while ((cl = rfbClientIteratorNext(it))) {
        struct viewer *v = cl->clientData;
        if (!v) continue;
        if (cl->state == RFB_NORMAL) {
            n++;
            if (!v->greeted) {
                v->greeted = 1;
                ldaemon_log("%s: logged in%s", cl->host, cl->viewOnly ? ", only watching" : "");
            }
        } else if (cl->state != RFB_SHUTDOWN && now_ms() - v->since > LOGIN_MS) {
            ldaemon_log("%s: did not log in within %d s", cl->host, LOGIN_MS / 1000);
            rfbCloseClient(cl);
        }
    }
    rfbReleaseClientIterator(it);
    return n;
}

/* ---- The picture --------------------------------------------------------------- */

static struct shot shot;
static uint32_t *picture;               /* LibVNCServer's frame buffer */

/* Over the last picture while the password prompt is up: nobody may copy the
   screen then, but what is typed goes to it. */
static void draw_notice(void)
{
    static const char *const line[] = { "LeptOS is asking for a password.",
                                        "Its screen is not shown until that is done." };
    int w = 43 * 8 + 32, h = 2 * 18 + 24;
    int x = (screen->width - w) / 2, y = (screen->height - h) / 2;
    if (x < 0 || y < 0) return;
    rfbFillRect(screen, x, y, x + w, y + h, 0xFFFFFF);
    rfbFillRect(screen, x + 2, y + 2, x + w - 2, y + h - 2, 0x202838);
    for (int i = 0; i < 2; i++)
        rfbDrawString(screen, &default8x16Font, x + 16, y + 24 + i * 18, line[i], 0xFFFFFF);
    rfbMarkRectAsModified(screen, x, y, x + w, y + h);
}

static int resize_picture(void)
{
    uint32_t *old = picture, *new = malloc((size_t)shot.width * shot.height * 4);
    if (!new) return -1;
    memcpy(new, shot.pixels, (size_t)shot.width * shot.height * 4);
    picture = new;
    rfbNewFramebuffer(screen, (char *)new, shot.width, shot.height, 8, 3, 4);
    free(old);
    ldaemon_log("the screen is now %dx%d", shot.width, shot.height);
    return 0;
}

/* Copy what changed; 1 if anything did. */
static int update_picture(void)
{
    static int notice, failed;
    int e = shot_update(&shot), changed = 0;
    if (e == RAT_EBUSY) {
        if (!notice) draw_notice();
        notice = 1;
        return 0;
    }
    if (e < 0) {
        if (e != failed) ldaemon_log("no picture of the screen: error %d", e);
        failed = e;
        return 0;
    }
    notice = failed = 0;                /* (a notice differs: it goes by itself) */
    int w = shot.width, h = shot.height;
    if (w != screen->width || h != screen->height) return resize_picture() == 0;
    for (int y = 0; y < h; y += TILE) {
        int th = h - y < TILE ? h - y : TILE, from = -1;
        for (int x = 0; x <= w; x += TILE) {
            int tw = w - x < TILE ? w - x : TILE, differs = 0;
            for (int r = y; r < y + th && tw > 0 && !differs; r++)
                differs = memcmp(shot.pixels + (size_t)r * w + x, picture + (size_t)r * w + x, tw * 4) != 0;
            if (differs) {
                for (int r = y; r < y + th; r++)
                    memcpy(picture + (size_t)r * w + x, shot.pixels + (size_t)r * w + x, tw * 4);
                if (from < 0) from = x;
                changed = 1;
            } else if (from >= 0) {     /* a run of changed tiles ended */
                rfbMarkRectAsModified(screen, from, y, x < w ? x : w, y + th);
                from = -1;
            }
        }
        if (from >= 0) rfbMarkRectAsModified(screen, from, y, w, y + th);
    }
    return changed;
}

/* ---- The main thread's round ------------------------------------------------------ */

/* The layout and the hand of whoever is at the screen, from the file that
   LeptOS's Input settings write. At the login screen: LeptOS's defaults. */
static void session_tick(void)
{
    char lay[8] = "us", path[600], line[128];
    int left = 0;
    uint32_t uid;
    struct passwd *pw = session_user(&uid) ? getpwuid(uid) : NULL;
    if (pw && pw->pw_dir) {
        snprintf(path, sizeof path, "%s/.config/input", pw->pw_dir);
        FILE *f = fopen(path, "r");
        while (f && fgets(line, sizeof line, f)) {
            line[strcspn(line, "\r\n")] = '\0';
            if (strncmp(line, "layout=", 7) == 0) snprintf(lay, sizeof lay, "%.7s", line + 7);
            if (strncmp(line, "left_handed=", 12) == 0) left = atoi(line + 12) != 0;
        }
        if (f) fclose(f);
    }
    pthread_mutex_lock(&input_lock);
    memcpy(layout, lay, sizeof layout);
    left_handed = left;
    pthread_mutex_unlock(&input_lock);
}

static void tick(void *ud)
{
    static uint64_t next_slow, last_change;
    static int viewers;
    uint64_t start = now_ms();
    int before = viewers;
    viewers = look_at_viewers();
    if (start >= next_slow || (viewers && !before)) {
        next_slow = start + 500;
        if (viewers) session_tick();
        if (opt.clipboard) clip_tick(viewers);
    }
    unsigned wait = 250;                /* nobody is watching */
    if (viewers) {
        if (update_picture()) last_change = start;
        uint64_t end = now_ms(), recent = last_change > last_input ? last_change : last_input;
        wait = end - recent < 1000 ? FRAME_MS : IDLE_MS;
        /* The screen's own programs need the processor too. */
        unsigned cost = end - start;
        if (wait < cost * 3) wait = cost * 3;
        else wait -= cost < wait ? cost : wait - 1;
    } else shot_free(&shot);
    ldaemon_after(wait ? wait : 1, tick, ud);
}

/* ---- Starting ------------------------------------------------------------------------ */

static void no_log(const char *format, ...) { (void)format; }
static void err_log(const char *format, ...)
{
    char line[256];
    va_list ap;
    va_start(ap, format);
    vsnprintf(line, sizeof line, format, ap);
    va_end(ap);
    line[strcspn(line, "\n")] = '\0';
    if (strstr(line, "password check failed")) return;  /* check_password said so */
    ldaemon_log("%s", line);
}

/* An arrow, for viewers to draw themselves: LeptOS does not say what its
   pointer looks like now. X: black, .: white. */
static rfbCursorPtr arrow(void)
{
    static const char *const rows[] = {
        "X           ", "XX          ", "X.X         ", "X..X        ", "X...X       ", "X....X      ",
        "X.....X     ", "X......X    ", "X.......X   ", "X........X  ", "X.....XXXXX ", "X..X..X     ",
        "X.X X..X    ", "XX  X..X    ", "X    X..X   ", "     X..X   ", "      XX    ",
    };
    enum { W = 12, H = sizeof rows / sizeof rows[0] };
    static char shape[W * H + 1], mask[W * H + 1];
    for (int i = 0; i < W * H; i++) {
        char c = rows[i / W][i % W];
        shape[i] = c == '.' ? 'x' : ' ';        /* the foreground: white */
        mask[i] = c == ' ' ? ' ' : 'x';
    }
    rfbCursorPtr c = rfbMakeXCursor(W, H, shape, mask);
    c->foreRed = c->foreGreen = c->foreBlue = 0xFFFF;
    c->backRed = c->backGreen = c->backBlue = 0;
    c->xhot = c->yhot = 0;
    return c;
}

static int on_start(void *ud)
{
    char full[PASSWD_MAX + 1], view[PASSWD_MAX + 1];
    static char name[96] = "LeptOS";
    const char *why;
    if (geteuid() != 0) { ldaemon_log("only root can feed the keyboard and mouse"); return 1; }
    int n = opt.no_password || passwd_load(opt.passwd, full, view, &why);
    memset(full, 0, sizeof full);
    memset(view, 0, sizeof view);
    if (!n) {
        ldaemon_log("no password: %s: %s", opt.passwd, why);
        ldaemon_log("set one with: sudo /apps/vncd/bin/vncpasswd");
        return 1;
    }
    /* After a boot the display server may come later than we do. */
    int e = 0;
    for (int i = 0; i < 100; i++) {
        e = shot_update(&shot);
        if (e != RAT_ENOENT && e != RAT_EBUSY) break;
        usleep(300000);
    }
    if (e < 0) { ldaemon_log("no picture of the screen: error %d", e); return 1; }

    rfbLog = no_log;
    rfbErr = err_log;
    int argc = 1;
    char *argv[] = { "vncd", NULL };
    screen = rfbGetScreen(&argc, argv, shot.width, shot.height, 8, 3, 4);
    picture = malloc((size_t)shot.width * shot.height * 4);
    if (!screen || !picture) { ldaemon_log("out of memory"); return 1; }
    memcpy(picture, shot.pixels, (size_t)shot.width * shot.height * 4);
    char host[65];
    if (gethostname(host, sizeof host) == 0 && host[0]) snprintf(name, sizeof name, "LeptOS (%s)", host);
    screen->desktopName = name;
    screen->frameBuffer = (char *)picture;
    screen->port = opt.port;
    screen->ipv6port = -1;
    screen->httpPort = 0;
    if (opt.localhost) screen->listenInterface = htonl(INADDR_LOOPBACK);
    screen->alwaysShared = TRUE;        /* a new viewer does not end the others */
    screen->authPasswdData = opt.no_password ? NULL : (void *)opt.passwd;       /* not NULL: ask for a password */
    screen->passwordCheck = check_password;
    screen->newClientHook = on_new;
    screen->kbdAddEvent = on_key;
    screen->kbdReleaseAllKeys = release_all;
    screen->ptrAddEvent = on_pointer;
    screen->deferPtrUpdateTime = 0;
    if (opt.clipboard) {
        screen->setXCutText = on_cut_latin1;
        screen->setXCutTextUTF8 = on_cut_utf8;
    }
    screen->permitFileTransfer = FALSE;
    screen->maxClientWait = 10000;
    rfbSetCursor(screen, arrow());
    rfbRegisterProtocolExtension(&qemu);
    rfbInitServer(screen);
    if (screen->listenSock == RFB_INVALID_SOCKET) {
        ldaemon_log("cannot listen on port %d (is another server there?)", opt.port);
        return 1;
    }
    rfbRunEventLoop(screen, 1000000, TRUE);
    ldaemon_log("listening on port %d%s%s, %dx%d", opt.port, opt.localhost ? " (this machine only)" : "",
                opt.no_password ? ", without a password" : "",
                shot.width, shot.height);
    tick(ud);
    return 0;
}

static void on_stop(void *ud)
{
    /* No key stays down. The sockets close with the process. */
    pthread_mutex_lock(&input_lock);
    while (nheld) let_go(nheld - 1);
    if (buttons_now) feed_buttons(0, 0);
    ldaemon_log("stopping");
    fflush(NULL);
    _exit(0);                           /* the viewers' threads just end */
}

static int usage(int status)
{
    fprintf(status ? stderr : stdout,
            "usage: vncd [options]        LeptOS's screen for VNC viewers\n"
            "  -p PORT          listen there (default 5900)\n"
            "  --localhost      only for connections from this machine (an SSH tunnel)\n"
            "  --no-password    ask for no password: SSH and its keys decide who comes in.\n"
            "                   Only with --localhost, which it implies. Every user and\n"
            "                   program of this machine can then use the screen\n"
            "  --view-only      viewers may watch, not type or click\n"
            "  --no-clipboard   leave the clipboard alone\n"
            "  --passwd FILE    the password file (default %s; see vncpasswd)\n", PASSWD_FILE);
    return status;
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "-p") == 0 && i + 1 < argc) {
            char *end;
            long p = strtol(argv[++i], &end, 10);
            if (*end || p < 1 || p > 65535) { fprintf(stderr, "vncd: not a port: %s\n", argv[i]); return 2; }
            opt.port = p;
        } else if (strcmp(a, "--localhost") == 0) opt.localhost = 1;
        else if (strcmp(a, "--no-password") == 0) opt.no_password = opt.localhost = 1;
        else if (strcmp(a, "--view-only") == 0) opt.view_only = 1;
        else if (strcmp(a, "--no-clipboard") == 0) opt.clipboard = 0;
        else if (strcmp(a, "--passwd") == 0 && i + 1 < argc) opt.passwd = argv[++i];
        else if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) return usage(0);
        else return usage(2);
    }
    struct ldaemon_events ev = { .on_start = on_start, .on_stop = on_stop };
    return ldaemon_run(&ev, NULL);
}
