/*
 * hosttest.c - ../host.c with a guest that is played here and with windows
 * that come and go as they like: some end well, some vanish in the middle,
 * some talk nonsense. hosttest DIR SEED SECONDS. Build it with the address
 * and with the thread sanitizer.
 */
#define _GNU_SOURCE
#include <stdatomic.h>
#include <sys/wait.h>
#include <time.h>
#include "../host.c"

/* ---- The guest: every session echoes, 'q' ends it with status 7 --------------------- */

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_news = PTHREAD_COND_INITIALIZER;
static struct got { struct got *next; size_t n; unsigned char b[]; } *g_first, **g_last = &g_first;
static struct { unsigned number; uint32_t credit, owed; int leave; } g[64];
static int halted;
static atomic_int bad, ended, vanished, refused, still;

int link_send(const void *p, size_t n)
{
    struct got *m = malloc(sizeof *m + n);
    memcpy(m->b, p, n);
    m->n = n;
    m->next = NULL;
    pthread_mutex_lock(&g_lock);
    *g_last = m;
    g_last = &m->next;
    pthread_cond_signal(&g_news);
    pthread_mutex_unlock(&g_lock);
    return 0;
}
void machine_kill(void) { halted = 1; }
static void reply(unsigned s, int type, const void *p, uint32_t n)
{
    static unsigned char b[sizeof(struct frame) + FRAME_MAX];
    struct frame f = { (uint16_t)s, (uint8_t)type, PROTO_VERSION, n };
    memcpy(b, &f, sizeof f);
    if (n) memcpy(b + sizeof f, p, n);
    size_t half = (size_t)rand() % (sizeof f + n);          /* in two pieces */
    host_received(b, half);
    host_received(b + half, sizeof f + n - half);
}
static void *guest(void *unused)
{
    static char text[FRAME_MAX];
    memset(text, 'x', sizeof text);
    reply(0, HELLO, NULL, 0);
    for (;;) {
        pthread_mutex_lock(&g_lock);
        while (!g_first) pthread_cond_wait(&g_news, &g_lock);
        struct got *m = g_first;
        if (!(g_first = m->next)) g_last = &g_first;
        pthread_mutex_unlock(&g_lock);
        struct frame f;
        memcpy(&f, m->b, sizeof f);
        int i, n = 0;
        if (f.type == HALT) { free(m); return unused; }
        for (i = 0; i < 64 && !(g[i].number == f.session && g[i].number); i++) ;
        if (f.type == OPEN) {
            if (i < 64) { printf("FAIL: opened twice\n"); bad = 1; }
            for (i = 0; i < 64 && g[i].number; i++) ;
            if (i == 64) { printf("FAIL: sessions are left\n"); bad = 1; exit(1); }
            g[i].number = f.session; g[i].credit = WINDOW; g[i].owed = 0; g[i].leave = 0;
        }
        if (i < 64) {
            if (f.type == IN) { g[i].owed += f.size * 50; reply(f.session, CREDIT, &f.size, 4); if (memchr(m->b + sizeof f, 'q', f.size)) g[i].leave = 1; }
            if (f.type == CREDIT) { uint32_t c; memcpy(&c, m->b + sizeof f, 4); g[i].credit += c; if (g[i].credit > WINDOW) { printf("FAIL: too much credit\n"); bad = 1; } }
            if (f.type == SIGNAL || f.type == IN_END) g[i].leave = 1;
            while (g[i].owed && g[i].credit) {
                uint32_t k = g[i].owed < g[i].credit ? g[i].owed : g[i].credit;
                if (k > FRAME_MAX) k = FRAME_MAX;
                reply(f.session, rand() % 2 ? OUT : ERR, text, k);
                g[i].owed -= k; g[i].credit -= k;
            }
            if (g[i].leave && !g[i].owed) { reply(f.session, EXIT, &(char){ 7 }, 1); g[i].number = 0; }
        }
        for (i = 0; i < 64; i++) n += g[i].number != 0;
        still = n;
        free(m);
    }
}

/* ---- Windows ------------------------------------------------------------------------------ */

static const char *dir;
static time_t end;

static void send_one(int fd, int type, const void *p, uint32_t n)
{
    struct frame f = { 1, (uint8_t)type, PROTO_VERSION, n };
    if (transfer(fd, &f, sizeof f, 1) == 0) transfer(fd, (void *)p, n, 1);
}

static void *person(void *arg)
{
    unsigned r = (unsigned)(uintptr_t)arg;
    char *b = malloc(FRAME_MAX);
    while (time(NULL) < end) {
        int fd = host_reach(dir);
        if (fd < 0) { refused++; usleep(1000); continue; }
        char hello[sizeof(struct open) + 2] = { 0 };
        uint32_t want = 0, got = 0;
        int how = rand_r(&r) % 6, over = 0;
        if (how == 5) {                             /* nonsense */
            for (int i = 0; i < 200; i++) b[i] = (char)rand_r(&r);
            transfer(fd, b, 200, 1);
            close(fd);
            continue;
        }
        send_one(fd, OPEN, hello, sizeof hello);
        for (int i = rand_r(&r) % 5; i >= 0; i--) {
            uint32_t n = 1 + (uint32_t)(rand_r(&r) % 900);
            memset(b, 'a', n);
            if (!i) b[0] = 'q';
            send_one(fd, IN, b, n);
            want += n * 50;
        }
        while (!over) {
            struct frame f;
            if (how == 4 && got > want / 2) break;  /* the window is killed */
            if (transfer(fd, &f, sizeof f, 0) != 0 || transfer(fd, b, f.size, 0) != 0) { printf("FAIL: cut off\n"); bad = 1; break; }
            if (f.type == EXIT) { over = 1; if (b[0] != 7 || got != want) { printf("FAIL: %u bytes, not %u\n", got, want); bad = 1; } }
            if (f.type == OUT || f.type == ERR) { got += f.size; send_one(fd, CREDIT, &f.size, 4); }
        }
        close(fd);
        if (over) ended++; else vanished++;
    }
    free(b);
    return NULL;
}

int main(int argc, char **argv)
{
    pthread_t t[14], u;
    if (argc != 4) return 2;
    dir = argv[1];
    srand((unsigned)atoi(argv[2]));
    end = time(NULL) + atoi(argv[3]);
    if (fork() == 0) {                              /* (they ask whether another process has the lock) */
        for (int i = 0; i < 14; i++) pthread_create(&t[i], NULL, person, (void *)(uintptr_t)(atoi(argv[2]) * 100 + i));
        for (int i = 0; i < 14; i++) pthread_join(t[i], NULL);
        printf("%s: windows, seed %s: %d ended, %d vanished, %d had to wait\n", bad || ended < 20 ? "FAIL" : "PASS", argv[2], ended, vanished, refused);
        fflush(stdout);
        _exit(bad || ended < 20);
    }
    int l = host_lock(dir), status;
    if (l < 0 || host_prepare(dir) != 0) return 2;
    pthread_create(&u, NULL, guest, NULL);
    wait(&status);
    sleep(2);
    int left = host_windows(), slots = 0;
    pthread_mutex_lock(&lock);
    for (int i = 0; i < SLOTS; i++) slots += windows[i].used;
    printf("%s: nothing is left: %d sockets, %d slots, %d sessions\n", left || slots || still || bad ? "FAIL" : "PASS", left, slots, still);
    fflush(stdout);
    _exit(status != 0 || left || slots || still || bad);
}
