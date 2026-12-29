/*
 * filestest.c - the file server (../files.c) against a guest that sends
 * nonsense: messages that are nearly right, with random numbers, names and
 * lengths. filestest DIR SEED SECONDS. Build it with the sanitizers.
 * It makes DIR (which must be empty) its root first, or ends: the messages
 * delete and rename whatever they can reach.
 */
#define _GNU_SOURCE
#include <sched.h>
#include <time.h>
#include "../files.c"

static uint8_t message[MESSAGE_MAX], reply[MESSAGE_MAX];
static size_t message_size;
static int waiting;
static size_t replied;

int queue_take(struct device *d, int q, struct request *r) { (void)d; (void)q; (void)r; return waiting ? waiting-- : 0; }
void queue_done(struct device *d, int q, const struct request *r, uint32_t n) { (void)d; (void)q; (void)r; replied = n; }
void device_interrupt(struct device *d) { (void)d; }
size_t request_read(const struct request *r, size_t s, void *to, size_t n)
{
    (void)r; (void)s;
    if (n > message_size) n = message_size;
    memcpy(to, message, n);
    return n;
}
size_t request_write(const struct request *r, size_t s, const void *from, size_t n) { (void)r; (void)s; memcpy(reply, from, n); return n; }

static void p(uint64_t v, int n) { memcpy(message + message_size, &v, (size_t)n); message_size += (size_t)n; }
static void name(void)
{
    static const char *const names[] = { "a", "b", "c", "d", "e", "..", ".", "", "a/b", ".linux-deleted-1", "/mnt/leptos/a", "/mnt/leptos", "../../..", "9P2000.L" };
    const char *s = names[rand() % (rand() % 3 ? 5 : 14)];
    char longer[5000];
    if (rand() % 60 == 0) {
        size_t n = (size_t)(rand() % 4999);
        memset(longer, 'n', n);
        longer[n] = 0;
        s = longer;
    }
    p(strlen(s), 2);
    memcpy(message + message_size, s, strlen(s));
    message_size += strlen(s);
}

int main(int argc, char **argv)
{
    /* 4: a number of 4 bytes, f: a fid, s: a string, and so on */
    static const struct { int type; const char *what; } kinds[] = {
        { 8, "f" }, { 12, "fo" }, { 14, "fsom4" }, { 16, "fss4" }, { 18, "fsm444" }, { 20, "ffs" }, { 22, "f" }, { 24, "f8" },
        { 26, "ftm00z8888" }, { 40, "fz4" }, { 50, "f4" }, { 52, "f1488 4s" }, { 54, "f1884s" }, { 70, "ffs" }, { 72, "fsm4" },
        { 74, "fsfs" }, { 76, "fsu" }, { 100, "vs" }, { 104, "f4ss4" }, { 108, "2" }, { 110, "ffw" }, { 110, "ffw" }, { 110, "ffw" },
        { 116, "fzn" }, { 118, "fzd" }, { 120, "f" }, { 122, "f" }, { 12, "fo" }, { 14, "fsom4" },
    };
    if (argc != 4) return 2;
    srand((unsigned)atoi(argv[2]));
    tzset();
    if (rmdir(argv[1]) != 0 || mkdir(argv[1], 0755) != 0 || unshare(CLONE_NEWUSER | CLONE_NEWNS) != 0 || chroot(argv[1]) != 0 || chdir("/") != 0) {
        perror("filestest: its own root");
        return 2;
    }
    struct stat st;
    if (stat("/home", &st) == 0 || stat("/etc", &st) == 0) return 2;
    struct device *d = files_device("/none");
    unsigned long sent = 0, good = 0;
    time_t end = time(NULL) + atoi(argv[3]);
    while (time(NULL) < end) {
        for (int i = 0; i < 1000; i++) {
            int k = rand() % (int)(sizeof kinds / sizeof *kinds);
            if (kinds[k].type == 100 && rand() % 50) k = 18;            /* (forgets everything) */
            message_size = 4;
            p((uint64_t)kinds[k].type, 1);
            p((uint64_t)rand(), 2);
            for (const char *w = kinds[k].what; *w; w++) switch (*w) {
                case 'f': p((uint64_t)(rand() % 40), 4); break;
                case '1': p((uint64_t)rand(), 1); break;
                case '2': p((uint64_t)rand(), 2); break;
                case '4': p((uint64_t)rand() * 3, 4); break;
                case '0': p(0, 4); break;
                case '8': p(rand() % 2 ? (uint64_t)rand() : ~(uint64_t)rand(), 8); break;
                case 'z': p(rand() % 9 ? (uint64_t)(rand() % 3000) : ~(uint64_t)(rand() % 3000), 8); break;
                case 'n': p(rand() % 9 ? (uint64_t)(rand() % 9000) : ~0u, 4); break;
                case 'o': p((uint64_t)(rand() % 3 | (rand() % 4 ? 0 : 01000) | (rand() % 4 ? 0 : 0200)), 4); break;
                case 'm': p((rand() % 9 ? 0100000u : (uint64_t)(rand() % 16) << 12) | (rand() % 4 ? 0700u : (uint64_t)(rand() & 0777)), 4); break;
                case 't': p((uint64_t)(rand() & 0x1BF), 4); break;
                case 'u': p(rand() % 2 ? 0x200 : 0, 4); break;
                case 'v': p(rand() % 9 ? 65536 : (uint64_t)rand() % 70000, 4); break;
                case 's': name(); break;
                case 'w': { int n = rand() % 20 ? rand() % 4 : rand() % 30; p((uint64_t)n, 2); while (n-- && message_size < 50000) name(); break; }
                case 'd': { int n = rand() % 5000; p(rand() % 9 ? (uint64_t)n : (uint64_t)rand(), 4); message_size += (size_t)n; break; }
            }
            if (rand() % 20 == 0) message_size = 4 + (size_t)rand() % (message_size - 3);
            uint32_t size = rand() % 30 ? (uint32_t)message_size : (uint32_t)rand();
            memcpy(message, &size, 4);
            chmod("/", 0755);           /* (it may have taken its own rights away) */
            waiting = 1;
            replied = 0;
            d->work(d);
            sent++;
            if (message_size >= 7) {
                memcpy(&size, reply, 4);
                if (replied != size || size < 7 || size > MESSAGE_MAX || memcmp(reply + 5, message + 5, 2) || (reply[4] != 7 && reply[4] != message[4] + 1)) {
                    printf("FAIL: a bad answer to %d\n", message[4]);
                    return 1;
                }
                good += reply[4] != 7;
            }
            int n = 0, own = 0;
            EACH(f) { n += f->fd >= 0; own += f->open == 1; }
            if (n != fds || fds > FDS_MAX) { printf("FAIL: %d descriptors, counted %d\n", n, fds); return 1; }
        }
    }
    chmod("/", 0755);
    files_end();
    DIR *left = opendir("/");
    struct dirent *e;
    while (left && (e = readdir(left))) if (hidden(e->d_name)) { printf("FAIL: %s is left\n", e->d_name); return 1; }
    if (left) closedir(left);
    printf("PASS: files, seed %s: %lu messages, %lu of them carried out\n", argv[2], sent, good);
    return 0;
}
