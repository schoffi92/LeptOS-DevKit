/* common.c - see common.h. Plain POSIX: LeptOS (TinyCC) and Linux. */
#include "common.h"

#include <pwd.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <zlib.h>

extern char **environ;

int say(const char *what, const char *fmt, ...)
{
    va_list ap;
    fflush(stdout);
    fprintf(stderr, "%s: ", program);
    if (what)
        fprintf(stderr, "%s: ", what);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    return 1;
}

void *must(void *p)
{
    if (!p) {
        say(NULL, "out of memory");
        exit(1);
    }
    return p;
}

char *dup_text(const char *s) { return must(strdup(s)); }

const char *path(const char *fmt, ...)
{
    static char buf[16][512];
    static int at;
    va_list ap;
    at = (at + 1) % 16;
    va_start(ap, fmt);
    int n = vsnprintf(buf[at], sizeof buf[at], fmt, ap);
    va_end(ap);
    if (n < 0 || n >= (int)sizeof buf[at]) {
        say(NULL, "a path is too long");
        exit(1);
    }
    return buf[at];
}

/* ---- Files --------------------------------------------------------------- */

char *read_file(const char *p, size_t max, size_t *size)
{
    struct stat st;
    char *d = NULL;
    int fd = open(p, O_RDONLY);
    if (fd < 0)
        return NULL;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        errno = EINVAL;
    } else if ((unsigned long long)st.st_size > max) {
        errno = EFBIG;
    } else {
        size_t n = 0, want = (size_t)st.st_size;
        d = must(malloc(want + 1));
        while (n < want) {
            ssize_t k = read(fd, d + n, want - n);
            if (k < 0 && errno == EINTR)
                continue;
            if (k <= 0)
                break;
            n += (size_t)k;
        }
        if (n < want) {
            free(d);
            d = NULL;
            errno = EIO;
        } else {
            d[n] = '\0';
            if (size)
                *size = n;
        }
    }
    int e = errno;
    close(fd);
    errno = e;
    return d;
}

static int write_all(int fd, const char *d, size_t n)
{
    while (n) {
        ssize_t k = write(fd, d, n);
        if (k < 0 && errno == EINTR)
            continue;
        if (k <= 0) {
            if (k == 0)
                errno = ENOSPC;
            return -1;
        }
        d += k;
        n -= (size_t)k;
    }
    return 0;
}

/* Finish a file written beside its place, or take it away. */
static int put_in_place(int fd, int bad, const char *tmp, const char *p, mode_t mode)
{
    int e = errno;
    if (!bad && fsync(fd) != 0)
        bad = 1, e = errno;
    if (close(fd) != 0 && !bad)
        bad = 1, e = errno;
    if (!bad && (chmod(tmp, mode) != 0 || rename(tmp, p) != 0))
        bad = 1, e = errno;
    if (!bad)
        return 0;
    unlink(tmp);
    return say(p, "%s", strerror(e));
}

int write_file(const char *p, const void *data, size_t n, mode_t mode)
{
    char tmp[600];
    snprintf(tmp, sizeof tmp, "%s.new-file", p);
    unlink(tmp);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0)
        return say(p, "%s", strerror(errno));
    return put_in_place(fd, write_all(fd, data, n), tmp, p, mode);
}

int copy_file(const char *from, const char *to, mode_t mode)
{
    char tmp[600], *buf = must(malloc(65536));
    int in = open(from, O_RDONLY), bad = 0;
    struct stat st;
    if (in < 0 || fstat(in, &st) != 0 || !S_ISREG(st.st_mode)) {
        say(from, "%s", in < 0 ? strerror(errno) : "not a file");
        if (in >= 0)
            close(in);
        free(buf);
        return 1;
    }
    snprintf(tmp, sizeof tmp, "%s.new-file", to);
    unlink(tmp);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) {
        bad = say(to, "%s", strerror(errno));
    } else {
        for (;;) {
            ssize_t k = read(in, buf, 65536);
            if (k < 0 && errno == EINTR)
                continue;
            bad = k < 0 || (k > 0 && write_all(fd, buf, (size_t)k) != 0);
            if (k <= 0 || bad)
                break;
        }
        bad = put_in_place(fd, bad, tmp, to, mode);
    }
    close(in);
    free(buf);
    return bad;
}

int make_dirs(const char *p, mode_t mode)
{
    char part[512];
    struct stat st;
    snprintf(part, sizeof part, "%s", p);
    for (char *s = part + 1;; s++)
        if (!*s || *s == '/') {
            char c = *s;
            *s = '\0';
            /* Looked at first: on LeptOS mkdir on a mounted disk is not EEXIST. */
            if ((stat(part, &st) != 0 || !S_ISDIR(st.st_mode)) && mkdir(part, mode) != 0)
                return say(part, "%s", strerror(errno));
            *s = c;
            if (!c)
                return 0;
        }
}

int remove_tree(const char *p)
{
    struct stat st;
    if (lstat(p, &st) != 0)
        return errno == ENOENT ? 0 : say(p, "%s", strerror(errno));
    if (!S_ISDIR(st.st_mode))
        return unlink(p) == 0 ? 0 : say(p, "%s", strerror(errno));
    /* The names first: some file systems lose their place when files go. */
    int bad = 0, n = 0, room = 0;
    char **names = NULL;
    DIR *d = opendir(p);
    if (!d)
        return say(p, "%s", strerror(errno));
    for (struct dirent *e; (e = readdir(d));) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        if (n == room)
            names = must(realloc(names, sizeof *names * (size_t)(room = room * 2 + 16)));
        names[n++] = dup_text(e->d_name);
    }
    closedir(d);
    for (int i = 0; i < n; i++) {
        size_t len = strlen(p) + strlen(names[i]) + 2;
        char *sub = must(malloc(len));
        snprintf(sub, len, "%s/%s", p, names[i]);
        bad |= remove_tree(sub);
        free(sub);
        free(names[i]);
    }
    free(names);
    if (!bad && rmdir(p) != 0)
        bad = say(p, "%s", strerror(errno));
    return bad;
}

/* ---- SHA-256 (FIPS 180-4) ------------------------------------------------- */

struct sha { uint32_t h[8]; uint8_t block[64]; uint64_t len; };

static void sha_block(uint32_t h[8], const uint8_t *p)
{
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
    uint32_t w[64], v[8];
#define ROR(x, n) ((x) >> (n) | (x) << (32 - (n)))
    for (int i = 0; i < 16; i++, p += 4)
        w[i] = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
    for (int i = 16; i < 64; i++)
        w[i] = w[i - 16] + w[i - 7] + (ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ w[i - 15] >> 3) +
               (ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ w[i - 2] >> 10);
    memcpy(v, h, sizeof v);
    for (int i = 0; i < 64; i++) {
        uint32_t a = v[0], e = v[4];
        uint32_t t1 = v[7] + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & v[5]) ^ (~e & v[6])) + K[i] + w[i];
        uint32_t t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & v[1]) ^ (a & v[2]) ^ (v[1] & v[2]));
        memmove(v + 1, v, 7 * sizeof *v);
        v[4] += t1;
        v[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++)
        h[i] += v[i];
}

static void sha_add(struct sha *s, const uint8_t *p, size_t n)
{
    while (n) {
        size_t at = s->len % 64, k = 64 - at < n ? 64 - at : n;
        memcpy(s->block + at, p, k);
        s->len += k;
        p += k;
        n -= k;
        if (at + k == 64)
            sha_block(s->h, s->block);
    }
}

int hash_file(const char *p, char hex[65])
{
    struct sha s = { { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab,
                       0x5be0cd19 }, { 0 }, 0 };
    static const uint8_t pad[64] = { 0x80 };
    int fd = open(p, O_RDONLY);
    ssize_t k;
    hex[0] = '\0';
    if (fd < 0)
        return -1;
    uint8_t *buf = must(malloc(65536)), len[8];
    while ((k = read(fd, buf, 65536)) > 0 || (k < 0 && errno == EINTR))
        if (k > 0)
            sha_add(&s, buf, (size_t)k);
    int e = errno;
    free(buf);
    close(fd);
    errno = e;
    if (k < 0)
        return -1;
    for (int i = 0; i < 8; i++)
        len[i] = (uint8_t)(s.len * 8 >> (56 - 8 * i));
    sha_add(&s, pad, 1 + (119 - s.len % 64) % 64);
    sha_add(&s, len, 8);
    for (int i = 0; i < 8; i++)
        snprintf(hex + 8 * i, 9, "%08x", (unsigned)s.h[i]);
    return 0;
}

/* ---- Names and versions --------------------------------------------------- */

static int word_ok(const char *s, size_t n, int dot)
{
    if (!n || n > 120 || (s[0] == '.' && (!dot || n == 1 || (n == 2 && s[1] == '.'))) || s[0] == '-')
        return 0;
    for (size_t i = 0; i < n; i++)
        if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= '0' && s[i] <= '9') ||
              strchr("._+-", s[i])))
            return 0;
    return 1;
}

int plain_name(const char *s) { return word_ok(s, strlen(s), 0); }

int plain_path(const char *s)
{
    if (strlen(s) > 250)
        return 0;
    for (;;) {
        size_t n = strcspn(s, "/");
        if (!word_ok(s, n, 1))
            return 0;
        if (!s[n])
            return 1;
        s += n + 1;
    }
}

/* Does s go on with what marks a version before the release? */
static int before_release(const char *s)
{
    static const char *const words[] = { "rc", "alpha", "beta", "preview", "pre", "dev" };
    if (*s && strchr("-._+~", *s))
        s++;
    for (size_t i = 0; i < sizeof words / sizeof *words; i++) {
        size_t n = strlen(words[i]);
        if (!strncasecmp(s, words[i], n) && !((s[n] | 32) >= 'a' && (s[n] | 32) <= 'z'))
            return 1;
    }
    return 0;
}

int version_cmp(const char *a, const char *b)
{
    int number = 0;                     /* a marker counts after a number only */
    while (*a || *b) {
        int pa = number && before_release(a), pb = number && before_release(b);
        if (pa != pb)
            return pa ? -1 : 1;
        number = *a >= '0' && *a <= '9';
        if (*a >= '0' && *a <= '9' && *b >= '0' && *b <= '9') {
            char *ea, *eb;
            unsigned long x = strtoul(a, &ea, 10), y = strtoul(b, &eb, 10);
            if (x != y)
                return x < y ? -1 : 1;
            a = ea;
            b = eb;
        } else if (*a != *b) {
            return (unsigned char)*a < (unsigned char)*b ? -1 : 1;
        } else {
            a++;
            b++;
        }
    }
    return 0;
}

/* ---- Programs ------------------------------------------------------------- */

/* Start argv in a folder: no file action for that on LeptOS, so we go there
   ourselves for the moment. */
static int start(const char *in, int out, char *const argv[], pid_t *pid)
{
    char here[512];
    posix_spawn_file_actions_t fa;
    int e;
    fflush(NULL);
    if (in && (!getcwd(here, sizeof here) || chdir(in) != 0))
        return say(in, "%s", strerror(errno));
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    if (out == -2)
        posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
    else if (out >= 0)
        posix_spawn_file_actions_adddup2(&fa, out, 1);
    if (out != -1)
        posix_spawn_file_actions_adddup2(&fa, 1, 2);
    e = posix_spawnp(pid, argv[0], &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    if (in && chdir(here) != 0)
        say(here, "%s", strerror(errno));
    return e ? say(argv[0], "%s", strerror(e)) : 0;
}

static int ended(pid_t pid)
{
    int st;
    while (waitpid(pid, &st, 0) < 0)
        if (errno != EINTR)
            return 127;
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}

int run(const char *in, int out, char *const argv[])
{
    pid_t pid;
    return start(in, out, argv, &pid) ? 127 : ended(pid);
}

char *run_text(const char *in, size_t max, char *const argv[])
{
    char name[] = "/tmp/scpt-XXXXXX", *t = NULL;
    int fd = mkstemp(name);
    if (fd < 0) {
        say(name, "%s", strerror(errno));
        return NULL;
    }
    int r = run(in, fd, argv);
    close(fd);
    if (r == 0)
        t = read_file(name, max, NULL);
    unlink(name);
    return t;
}

/* ---- JSON ----------------------------------------------------------------- */

const char *text_of(const cJSON *o, const char *key)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsString(v) ? v->valuestring : "";
}

int flag_of(const cJSON *o, const char *key)
{
    return cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, key));
}

double number_of(const cJSON *o, const char *key)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsNumber(v) ? v->valuedouble : 0;
}

/* ---- Zip ------------------------------------------------------------------ */

static uint32_t le(const uint8_t *p, int n)
{
    uint32_t v = 0;
    while (n--)
        v = v << 8 | p[n];
    return v;
}

static int read_at(int fd, uint32_t at, void *to, size_t n)
{
    char *p = to;
    if (lseek(fd, (off_t)at, SEEK_SET) < 0)
        return -1;
    while (n) {
        ssize_t k = read(fd, p, n);
        if (k < 0 && errno == EINTR)
            continue;
        if (k <= 0)
            return -1;
        p += k;
        n -= (size_t)k;
    }
    return 0;
}

/* The central directory (packs and patches have no comment after it). */
static uint8_t *zip_open(const char *zip, int *fd, uint32_t *size, uint32_t *count)
{
    uint8_t end[22], *d;
    off_t len;
    if ((*fd = open(zip, O_RDONLY)) < 0)
        return NULL;
    len = lseek(*fd, 0, SEEK_END);
    if (len >= 22 && len < 0x7fffffff && !read_at(*fd, (uint32_t)len - 22, end, 22) && le(end, 4) == 0x06054b50) {
        *count = le(end + 10, 2);
        *size = le(end + 12, 4);
        if (*size <= 1u << 22 && *size < len) {
            d = must(malloc(*size + 1));
            if (!read_at(*fd, le(end + 16, 4), d, *size))
                return d;
            free(d);
        }
    }
    close(*fd);
    return NULL;
}

static char *zip_read(int fd, const uint8_t *c, size_t max, size_t *size)
{
    uint32_t method = le(c + 10, 2), packed = le(c + 20, 4), full = le(c + 24, 4), at = le(c + 42, 4);
    uint8_t local[30];
    if (full > max || packed > max || (method && method != 8) || read_at(fd, at, local, 30) ||
        le(local, 4) != 0x04034b50)
        return NULL;
    char *in = must(malloc((size_t)packed + 1)), *out = in;
    int bad = read_at(fd, at + 30 + le(local + 26, 2) + le(local + 28, 2), in, packed);
    if (!bad && method == 8) {
        z_stream z;
        memset(&z, 0, sizeof z);
        out = must(malloc((size_t)full + 1));
        z.next_in = (Bytef *)in;
        z.avail_in = packed;
        z.next_out = (Bytef *)out;
        z.avail_out = full;
        bad = inflateInit2(&z, -15) != Z_OK;
        if (!bad) {
            int r = inflate(&z, Z_FINISH);
            bad = (r != Z_STREAM_END && !(r == Z_BUF_ERROR && !z.avail_in)) || z.total_out != full;
            inflateEnd(&z);
        }
        free(in);
    } else if (!bad && packed != full) {
        bad = 1;
    }
    if (!bad && crc32(crc32(0, NULL, 0), (Bytef *)out, full) != le(c + 16, 4))
        bad = 1;
    if (bad) {
        free(out);
        return NULL;
    }
    out[full] = '\0';
    if (size)
        *size = full;
    return out;
}

/* The next central header at *p, its name; NULL at the end or if damaged. */
static const uint8_t *zip_next(const uint8_t *d, uint32_t size, uint32_t *p, char name[256])
{
    const uint8_t *c = d + *p;
    if (*p + 46 > size || le(c, 4) != 0x02014b50)
        return NULL;
    uint32_t n = le(c + 28, 2);
    if (n > 255 || *p + 46 + n > size)
        return NULL;
    memcpy(name, c + 46, n);
    name[n] = '\0';
    *p += 46 + n + le(c + 30, 2) + le(c + 32, 2);
    return c;
}

char *zip_entry(const char *zip, const char *want, size_t max, size_t *size)
{
    int fd;
    uint32_t len, count, p = 0;
    char name[256], *r = NULL;
    uint8_t *d = zip_open(zip, &fd, &len, &count);
    if (!d)
        return NULL;
    while (count--) {
        const uint8_t *c = zip_next(d, len, &p, name);
        if (!c)
            break;
        if (!strcmp(name, want)) {
            r = zip_read(fd, c, max, size);
            break;
        }
    }
    free(d);
    close(fd);
    return r;
}

void cut_to_soname(char *name)
{
    char *so = strstr(name, ".so."), *d = so ? strchr(so + 4, '.') : NULL;
    if (d)
        *d = '\0';
}

int zip_names(const char *zip, void (*each)(const char *, void *), void *ctx)
{
    int fd;
    uint32_t len, count, p = 0;
    char name[256];
    uint8_t *d = zip_open(zip, &fd, &len, &count);
    if (!d)
        return 1;
    close(fd);
    while (count && zip_next(d, len, &p, name)) {
        each(name, ctx);
        count--;
    }
    free(d);
    return count != 0;
}

/* ---- Keys and signatures (minisign's formats) ------------------------------ */

int key_id(const char *s, char id[17])
{
    static const char set[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint8_t b[42];
    if (strlen(s) != 56 || strspn(s, set) != 56)
        return 0;
    for (int i = 0; i < 56; i += 4) {
        uint32_t v = 0;
        for (int j = 0; j < 4; j++)
            v = v << 6 | (uint32_t)(strchr(set, s[i + j]) - set);
        b[i / 4 * 3] = (uint8_t)(v >> 16);
        b[i / 4 * 3 + 1] = (uint8_t)(v >> 8);
        b[i / 4 * 3 + 2] = (uint8_t)v;
    }
    if (b[0] != 'E' || b[1] != 'd')
        return 0;
    for (int i = 0; i < 8; i++)
        snprintf(id + 2 * i, 3, "%02X", b[9 - i]);
    return 1;
}

int key_line(const char *from, char out[64])
{
    char id[17], *t, *l;
    if (key_id(from, id)) {
        strcpy(out, from);
        return 1;
    }
    out[0] = '\0';
    if (!(t = read_file(from, 4096, NULL)))
        return 0;
    for (l = strtok(t, "\r\n"); l && !out[0]; l = strtok(NULL, "\r\n"))
        if (key_id(l, id))
            strcpy(out, l);
    free(t);
    return out[0] != '\0';
}

int signed_by(const char *file, const char *sig, const char *key, char *comment, size_t size)
{
    char own[600];
    if (!sig) {
        snprintf(own, sizeof own, "%s.minisig", file);
        sig = own;
    }
    if (access(file, R_OK) != 0 || access(sig, R_OK) != 0)
        return 0;
    char *t = run_text(NULL, 16384, (char *const[]){ "minisign", "-Q", "-V", "-m", (char *)file, "-x", (char *)sig,
                                                     "-P", (char *)key, NULL });
    if (!t)
        return 0;
    if (comment)
        snprintf(comment, size, "%.*s", (int)strcspn(t, "\r\n"), t);
    free(t);
    return 1;
}

int zip_signed(const char *zip, const char *key, char *comment, size_t size)
{
    char dir[] = "/tmp/signed-XXXXXX", sums[40], sig[40];
    size_t n = 0, k = 0;
    char *s = zip_entry(zip, "SHA256SUMS", 1 << 22, &n), *m = zip_entry(zip, "SHA256SUMS.minisig", 4096, &k);
    int r = s && m ? 0 : -1;
    if (!r && mkdtemp(dir)) {           /* (a folder: nobody else can put a link there) */
        snprintf(sums, sizeof sums, "%s/s", dir);
        snprintf(sig, sizeof sig, "%s/m", dir);
        r = !write_file(sums, s, n, 0600) && !write_file(sig, m, k, 0600) && signed_by(sums, sig, key, comment, size);
        unlink(sums);
        unlink(sig);
        rmdir(dir);
    }
    free(s);
    free(m);
    return r;
}

void set_environment(void)
{
    const char *h = getenv("HOME");
    struct passwd *pw = h && *h == '/' ? NULL : getpwuid(getuid());
    if (pw)
        setenv("HOME", pw->pw_dir, 1);
    setenv("PATH", "/bin:/usr/local/bin", 0);
}
