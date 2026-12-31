/*
 * files.c: see files.h. A server for 9P2000.L, the way Linux knows it.
 *
 * The guest holds "fids", numbers for files; here each is a path, as LeptOS
 * has no openat(). When something is renamed or deleted, the paths of the
 * fids follow (forget, moved). LeptOS gives a program 32 descriptors, and
 * Linux programs open more files than that: only the FDS_MAX used last are
 * open here, the others are opened again when they are used. One that could
 * not be opened again (its mode changed) stays open.
 *
 * Linux programs go on using files that they have deleted; on LeptOS those
 * are lost at once. So an open file is only renamed (HIDDEN) when Linux
 * deletes it, and deleted when Linux closes it; the guest does not see it.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#ifdef __LeptOS__
#include <lept/fs.h>
#endif

#include "files.h"
#include "virtio.h"

#ifndef FDS_MAX
#define FDS_MAX 7
#endif
#define MESSAGE_MAX 65536u
#define PATH_SIZE   4096
#define HIDDEN      ".linux-deleted-"

struct fid {
    struct fid *next;
    uint32_t number;
    char *path;                 /* "" is the root */
    uint64_t id;                /* the file's */
    int directory;              /* and not a link to one: a file has one path only */
    int gone;                   /* the path names it no more */
    int hidden;                 /* Linux deleted it: the path is its HIDDEN one */
    /* open: */
    int open;                   /* 1: a file, 2: a directory */
    int fd, mode, keep;         /* -1: not at the moment; O_RDONLY...; do not close it */
    unsigned long used;
    char *names;                /* a directory's, each with its NUL; read at offset 0 */
    size_t names_size;
};
static struct fid *fids[256];
static int fds;
static unsigned long now;
static uint32_t message_max = MESSAGE_MAX;
static uint64_t disk_id;

/* ---- LeptOS's side --------------------------------------------------------------------- */

/* The same file, the same number. (LeptOS's st_ino has only 16 bits of it.) */
static uint64_t file_id(const char *path, const struct stat *st)
{
#ifdef __LeptOS__
    struct fs_stat f;
    if (fs_lstat(path, &f) == 0) return f.volume << 32 | f.inode;
#endif
    (void)path;
    return (uint64_t)st->st_dev << 48 ^ (uint64_t)st->st_ino;
}

static const char *real(const char *path) { return *path ? path : "/"; }

/* 0, or an errno. */
static int look(const char *path, struct stat *st, uint64_t *id)
{
    if (lstat(real(path), st) != 0) return errno;
    if (id) *id = file_id(real(path), st);
    return 0;
}

static int is_disk(const char *path)
{
    struct stat st;
    uint64_t id = 0;
    return look(path, &st, &id) == 0 && S_ISREG(st.st_mode) && id == disk_id;
}

/* This system's errno, as Linux numbers it. */
static uint32_t linux_errno(int e)
{
    switch (e) {
    case EDEADLK: return 35;
    case ENAMETOOLONG: return 36;
    case ENOSYS: return 38;
    case ENOTEMPTY: return 39;
    case ELOOP: return 40;
    case EPROTO: return 71;
    case EOVERFLOW: return 75;
    case EOPNOTSUPP: return 95;
    case ETIMEDOUT: return 110;
    case ESTALE: return 116;
    case EDQUOT: return 122;
    }
    return e > 0 && e <= 34 ? (uint32_t)e : 5;          /* 1 to 34 are the same everywhere */
}

/* ---- Fids ------------------------------------------------------------------------------ */

#define EACH(f) for (int i_ = 0; i_ < 256; i_++) for (struct fid *f = fids[i_]; f; f = f->next)

static struct fid *find(uint32_t number)
{
    struct fid *f = fids[number & 255];
    while (f && f->number != number) f = f->next;
    return f;
}

static struct fid *add(uint32_t number, const char *path, uint64_t id, int directory)
{
    struct fid *f = calloc(1, sizeof *f);
    if (!f || !(f->path = strdup(path))) { free(f); return NULL; }
    f->number = number;
    f->id = id;
    f->directory = directory;
    f->fd = -1;
    f->next = fids[number & 255];
    fids[number & 255] = f;
    return f;
}

static void shut(struct fid *f) { if (f->fd >= 0) { close(f->fd); f->fd = -1; fds--; } }

static int hidden(const char *name) { return !strncmp(name, HIDDEN, sizeof HIDDEN - 1); }

static void drop(struct fid *f)
{
    struct fid **p = &fids[f->number & 255];
    while (*p != f) p = &(*p)->next;
    *p = f->next;
    shut(f);
    if (f->hidden && f->open && !f->gone) {     /* the last that had it open? */
        int others = 0;
        EACH(g) others |= g->open && !g->gone && !strcmp(g->path, f->path);
        if (!others) unlink(f->path);
    }
    free(f->names);
    free(f->path);
    free(f);
}

static void drop_all(void) { for (int i = 0; i < 256; i++) while (fids[i]) drop(fids[i]); }

/* Room for one more descriptor. */
static int make_room(void)
{
    if (fds < FDS_MAX) return 0;
    struct fid *oldest = NULL;
    EACH(f) if (f->fd >= 0 && !f->keep && (!oldest || f->used < oldest->used)) oldest = f;
    if (!oldest) return EMFILE;
    shut(oldest);
    return 0;
}

static int ready(struct fid *f)         /* its descriptor, for reading or writing */
{
    f->used = ++now;
    if (f->fd >= 0) return 0;
    if (f->gone) return ESTALE;
    int e = make_room();
    if (e) return e;
    f->fd = open(real(f->path), f->mode);
    if (f->fd < 0) return errno;
    /* Somebody on LeptOS may have put another file in its place. */
    struct stat st;
    uint64_t id;
    if (look(f->path, &st, &id) != 0 || id != f->id) { close(f->fd); f->fd = -1; return ESTALE; }
    fds++;
    return 0;
}

/* Something is about to happen to `path` after which it might not open again. */
static void keep(const char *path)
{
    EACH(f) if (f->open == 1 && !f->gone && !strcmp(f->path, path) && ready(f) == 0) f->keep = 1;
}

static void forget(const char *path) { EACH(f) if (!strcmp(f->path, path)) f->gone = 1; }

static void moved(const char *from, const char *to)
{
    size_t n = strlen(from), m = strlen(to);
    EACH(f) {
        if (f->gone || strncmp(f->path, from, n) || (f->path[n] && f->path[n] != '/')) continue;
        char *p = malloc(m + strlen(f->path + n) + 1);
        if (!p) { f->gone = 1; continue; }
        memcpy(p, to, m);
        strcpy(p + m, f->path + n);
        free(f->path);
        f->path = p;
    }
}

/* ---- Messages --------------------------------------------------------------------------- */

static uint8_t in[MESSAGE_MAX], out[MESSAGE_MAX];
static size_t in_at, in_end, out_at;
static int short_;                      /* the message ended too early */

static uint64_t get(int n)
{
    uint64_t v = 0;
    if (in_end - in_at < (size_t)n) { short_ = 1; return 0; }
    memcpy(&v, in + in_at, (size_t)n);
    in_at += (size_t)n;
    return v;
}
static uint32_t get4(void) { return (uint32_t)get(4); }

static void put(uint64_t v, int n) { memcpy(out + out_at, &v, (size_t)n); out_at += (size_t)n; }
static void put_string(const char *s) { size_t n = strlen(s); put(n, 2); memcpy(out + out_at, s, n); out_at += n; }

static void put_qid(mode_t mode, uint64_t id)
{
    put(S_ISDIR(mode) ? 0x80 : S_ISLNK(mode) ? 0x02 : 0, 1);
    put(0, 4);                          /* no version: Linux must not keep what it read */
    put(id, 8);
}

/* A string of the message, into to[PATH_SIZE]. */
static void get_string(char *to)
{
    size_t n = (size_t)get(2);
    if (short_ || in_end - in_at < n || n >= PATH_SIZE || memchr(in + in_at, 0, n)) { short_ = 1; *to = 0; return; }
    memcpy(to, in + in_at, n);
    to[n] = 0;
    in_at += n;
}

static struct fid *get_fid(void) { return find(get4()); }

/* A name of the message in the directory d: its path. 0, or an errno. */
static int join(const struct fid *d, const char *name, char *to)
{
    if (!*name || strchr(name, '/') || !strcmp(name, ".") || !strcmp(name, "..")) return EINVAL;
    if (!d->directory) return ENOTDIR;
    if (d->gone || hidden(name)) return ENOENT;
    return snprintf(to, PATH_SIZE, "%s/%s", d->path, name) >= PATH_SIZE ? ENAMETOOLONG : 0;
}

static int get_path(const struct fid *d, char *to)
{
    static char name[PATH_SIZE];
    get_string(name);
    return short_ ? EPROTO : !d ? EBADF : join(d, name, to);
}

static int done(int r) { return r == 0 ? 0 : errno; }

/* The user's own files are root's in the guest, all others nobody's. */
static uint32_t guest_uid(uid_t u) { return u == getuid() ? 0 : 65534; }
static uint32_t guest_gid(gid_t g) { return g == getgid() ? 0 : 65534; }

/* A link's target as the guest must see it: LeptOS's / is not the guest's. */
static int target(const char *path, char *to)
{
    char b[PATH_SIZE];
    ssize_t n = readlink(real(path), b, sizeof b - sizeof GUEST_FILES);
    if (n < 0) return errno;
    b[n] = 0;
    sprintf(to, "%s%s", *b == '/' ? GUEST_FILES : "", b);
    return 0;
}

/* ---- What the guest asks for: 0 with the answer in `out`, or an errno ---------------------- */

enum {
    T_STATFS = 8, T_LOPEN = 12, T_LCREATE = 14, T_SYMLINK = 16, T_MKNOD = 18, T_RENAME = 20, T_READLINK = 22, T_GETATTR = 24,
    T_SETATTR = 26, T_READDIR = 40, T_FSYNC = 50, T_LOCK = 52, T_GETLOCK = 54, T_LINK = 70, T_MKDIR = 72, T_RENAMEAT = 74,
    T_UNLINKAT = 76, T_VERSION = 100, T_ATTACH = 104, T_FLUSH = 108, T_WALK = 110, T_READ = 116, T_WRITE = 118, T_CLUNK = 120,
    T_REMOVE = 122,
};

static char path[PATH_SIZE], path2[PATH_SIZE], text[PATH_SIZE + sizeof GUEST_FILES];

static int put_file(const char *p)      /* the qid of what is there now */
{
    struct stat st;
    uint64_t id;
    int e = look(p, &st, &id);
    if (!e) put_qid(st.st_mode, id);
    return e;
}

static int version(void)
{
    uint32_t size = get4();
    get_string(text);
    if (short_ || size < 4096) return EPROTO;
    drop_all();
    message_max = size < MESSAGE_MAX ? size : MESSAGE_MAX;
    put(message_max, 4);
    put_string(strcmp(text, "9P2000.L") ? "unknown" : "9P2000.L");
    return 0;
}

static int attach(void)
{
    uint32_t number = get4();
    struct stat st;
    uint64_t id;
    if (short_) return EPROTO;
    if (find(number)) return EBADF;
    int e = look("", &st, &id);
    if (e) return e;
    if (!add(number, "", id, 1)) return ENOMEM;
    put_qid(st.st_mode, id);
    return 0;
}

static int walk(void)
{
    struct fid *f = get_fid();
    uint32_t number = get4();
    int n = (int)get(2), did = 0, e = 0;
    if (short_ || n > 16) return EPROTO;
    if (!f || (number != f->number && find(number))) return EBADF;
    if (f->open && number == f->number) return EBADF;
    if (f->gone && n) return ENOENT;
    uint64_t id = f->id;
    int directory = f->directory;
    struct stat st;
    strcpy(path, f->path);
    size_t count_at = out_at;
    put(0, 2);
    for (; did < n; did++) {
        get_string(text);
        if (short_) return EPROTO;
        if (!directory) { e = ENOTDIR; break; }
        if (!strcmp(text, "..")) {
            char *slash = strrchr(path, '/');
            if (slash) *slash = 0;
        } else {
            size_t at = strlen(path);
            if (!*text || strchr(text, '/') || !strcmp(text, ".")) { e = EINVAL; break; }
            if (hidden(text)) { e = ENOENT; break; }
            if ((size_t)snprintf(path + at, sizeof path - at, "/%s", text) >= sizeof path - at) { e = ENAMETOOLONG; break; }
        }
        if ((e = look(path, &st, &id))) break;
        directory = S_ISDIR(st.st_mode);
        put_qid(st.st_mode, id);
    }
    if (did < n && did == 0) return e;
    out[count_at] = (uint8_t)did;
    if (did < n) return 0;              /* part of the way: no new fid */
    if (number == f->number) {
        char *p = strdup(path);
        if (!p) return ENOMEM;
        free(f->path);
        f->path = p;
        f->id = id;
        f->directory = directory;
        if (n) f->gone = f->hidden = 0;
        return 0;
    }
    struct fid *g = add(number, path, id, directory);
    if (!g) return ENOMEM;
    if (!n) {
        g->gone = f->gone;
        g->hidden = f->hidden;
    }
    return 0;
}

static int mode_of(uint32_t flags) { return (flags & 3) == 1 ? O_WRONLY : (flags & 3) == 2 ? O_RDWR : O_RDONLY; }

/* `extra`: O_CREAT and so on. */
static int open_file(struct fid *f, const char *p, uint32_t flags, int extra, mode_t mode)
{
    struct stat st;
    uint64_t id;
    int e = make_room();
    if (e) return e;
    int fd = open(real(p), mode_of(flags) | (flags & 01000 ? O_TRUNC : 0) | extra, mode);
    if (fd < 0) return errno;
    if ((e = look(p, &st, &id))) { close(fd); return e; }
    f->open = 1;
    f->fd = fd;
    f->mode = mode_of(flags);
    f->id = id;
    f->used = ++now;
    /* A new file may forbid what its maker may still do with it. */
    f->keep = (extra & O_CREAT) && (st.st_mode & 0600) != 0600;
    fds++;
    put_qid(st.st_mode, id);
    put(0, 4);
    return 0;
}

static int lopen(void)
{
    struct fid *f = get_fid();
    uint32_t flags = get4();
    struct stat st;
    uint64_t id;
    if (short_) return EPROTO;
    if (!f || f->open) return EBADF;
    if (f->gone) return ENOENT;
    int e = look(f->path, &st, &id);
    if (e) return e;
    if (S_ISDIR(st.st_mode)) {
        if (flags & 3) return EISDIR;
        DIR *d = opendir(real(f->path));        /* may it be read? */
        if (!d) return errno;
        closedir(d);
        f->open = 2;
        put_qid(st.st_mode, id);
        put(0, 4);
        return 0;
    }
    if (S_ISLNK(st.st_mode)) return ELOOP;
    if (!S_ISREG(st.st_mode)) return EACCES;    /* a device or a pipe here would hold up all the others */
    if (id == disk_id) return EBUSY;
    return open_file(f, f->path, flags, 0, 0);
}

static int lcreate(void)
{
    struct fid *f = get_fid();
    int e = get_path(f, path);
    uint32_t flags = get4(), mode = get4();
    struct stat st;
    if (short_) return EPROTO;
    if (e) return e;
    if (f->open) return EBADF;
    if (look(path, &st, NULL) == 0) {
        if (flags & 0200) return EEXIST;
        if (!S_ISREG(st.st_mode)) return EEXIST;
        if (is_disk(path)) return EBUSY;
    }
    char *p = strdup(path);
    if (!p) return ENOMEM;
    if ((e = open_file(f, path, flags, O_CREAT | (flags & 0200 ? O_EXCL : 0), mode & 07777))) { free(p); return e; }
    free(f->path);
    f->path = p;
    f->directory = 0;
    return 0;
}

static int read_file(void)
{
    struct fid *f = get_fid();
    uint64_t offset = get(8);
    uint32_t n = get4();
    if (short_) return EPROTO;
    if (!f || f->open != 1) return EBADF;
    int e = ready(f);
    if (e) return e;
    if (n > message_max - 11) n = message_max - 11;
    size_t at = 0;
    while (at < n) {
        ssize_t k = pread(f->fd, out + out_at + 4 + at, n - at, (off_t)(offset + at));
        if (k < 0 && errno == EINTR) continue;
        if (k < 0 && !at) return errno;
        if (k <= 0) break;
        at += (size_t)k;
    }
    put(at, 4);
    out_at += at;
    return 0;
}

static int write_file(void)
{
    struct fid *f = get_fid();
    uint64_t offset = get(8);
    uint32_t n = get4();
    if (short_ || n > in_end - in_at) return EPROTO;
    if (!f || f->open != 1) return EBADF;
    int e = ready(f);
    if (e) return e;
    size_t at = 0;
    while (at < n) {
        ssize_t k = pwrite(f->fd, in + in_at + at, n - at, (off_t)(offset + at));
        if (k < 0 && errno == EINTR) continue;
        if (k < 0 && !at) return errno;
        if (k <= 0) break;
        at += (size_t)k;
    }
    put(at, 4);
    return 0;
}

static int read_names(struct fid *f)
{
    if (f->gone) return ENOENT;
    DIR *d = opendir(real(f->path));
    if (!d) return errno;
    size_t size = 5, room = 1024;
    char *b = malloc(room);
    struct dirent *e;
    if (b) memcpy(b, ".\0..", 5);
    while (b && (e = readdir(d))) {
        size_t n = strlen(e->d_name) + 1;
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        if (size + n > room) {
            char *more = realloc(b, room = (room + n) * 2);
            if (!more) free(b);
            if (!(b = more)) break;
        }
        memcpy(b + size, e->d_name, n);
        size += n;
    }
    closedir(d);
    if (!b) return ENOMEM;
    free(f->names);
    f->names = b;
    f->names_size = size;
    return 0;
}

static int read_directory(void)         /* offsets: into f->names */
{
    struct fid *f = get_fid();
    uint64_t at = get(8);
    uint32_t most = get4();
    int e;
    if (short_) return EPROTO;
    if (!f || f->open != 2) return EBADF;
    if ((!at || !f->names) && (e = read_names(f))) return e;
    if (most > message_max - 11) most = message_max - 11;
    size_t start = out_at;
    put(0, 4);
    while (at < f->names_size) {
        const char *name = f->names + at;
        size_t n = strlen(name) + 1;
        struct stat st;
        uint64_t id;
        if (out_at - start - 4 + 24 + n - 1 > most) break;
        at += n;
        if (!strcmp(name, ".") || !strcmp(name, "..")) {
            strcpy(path, f->path);
            char *slash = strrchr(path, '/');
            if (name[1] && slash) *slash = 0;
        } else if ((e = join(f, name, path))) continue;
        if (look(path, &st, &id)) continue;             /* deleted since */
        put_qid(st.st_mode, id);
        put(at, 8);
        put(st.st_mode >> 12 & 15, 1);
        put_string(name);
    }
    uint32_t size = (uint32_t)(out_at - start - 4);
    memcpy(out + start, &size, 4);
    return 0;
}

static int getattr(void)
{
    struct fid *f = get_fid();
    struct stat st;
    uint64_t id;
    int e;
    if (short_) return EPROTO;
    if (!f) return EBADF;
    if (f->gone) {                      /* something else took its place; still open? */
        if (f->fd < 0) return ENOENT;
        if (fstat(f->fd, &st) != 0) return errno;
        st.st_nlink = 0;
        id = f->id;
    } else if ((e = look(f->path, &st, &id))) return e;
    if (f->hidden) st.st_nlink = 0;
    uint64_t size = (uint64_t)st.st_size;
    if (S_ISLNK(st.st_mode) && target(f->path, text) == 0) size = strlen(text);
    put(0x7FF, 8);
    put_qid(st.st_mode, id);
    put(st.st_mode, 4);
    put(guest_uid(st.st_uid), 4);
    put(guest_gid(st.st_gid), 4);
    put(st.st_nlink, 8);
    put(0, 8);
    put(size, 8);
    put(4096, 8);
    put((size + 511) / 512, 8);
    put((uint64_t)st.st_atim.tv_sec, 8); put((uint64_t)st.st_atim.tv_nsec, 8);
    put((uint64_t)st.st_mtim.tv_sec, 8); put((uint64_t)st.st_mtim.tv_nsec, 8);
    put((uint64_t)st.st_ctim.tv_sec, 8); put((uint64_t)st.st_ctim.tv_nsec, 8);
    for (int i = 0; i < 4; i++) put(0, 8);
    return 0;
}

static int setattr(void)
{
    enum { MODE = 1, UID = 2, GID = 4, LENGTH = 8, ATIME = 0x10, MTIME = 0x20, ATIME_SET = 0x80, MTIME_SET = 0x100 };
    struct fid *f = get_fid();
    uint32_t what = get4(), mode = get4(), uid = get4(), gid = get4();
    uint64_t size = get(8);
    struct timespec t[2];
    struct stat st;
    int e;
    t[0].tv_sec = (time_t)get(8); t[0].tv_nsec = (long)get(8);
    t[1].tv_sec = (time_t)get(8); t[1].tv_nsec = (long)get(8);
    if (short_) return EPROTO;
    if (!f) return EBADF;
    if (f->gone) {
        if (what & LENGTH && f->fd >= 0) return done(ftruncate(f->fd, (off_t)size));
        return ENOENT;
    }
    if ((e = look(f->path, &st, NULL))) return e;
    if (what & UID && uid != guest_uid(st.st_uid)) return EPERM;
    if (what & GID && gid != guest_gid(st.st_gid)) return EPERM;
    if (S_ISLNK(st.st_mode)) return what & (MODE | LENGTH) ? EOPNOTSUPP : 0;
    if (what & LENGTH) {
        if (S_ISREG(st.st_mode) && is_disk(f->path)) return EBUSY;
        /* Through its descriptor if it may write: the mode may forbid to open it again. */
        int by_fd = f->open == 1 && f->mode != O_RDONLY && ready(f) == 0;
        if ((by_fd ? ftruncate(f->fd, (off_t)size) : truncate(real(f->path), (off_t)size)) != 0) return errno;
    }
    if (what & MODE) {
        keep(f->path);
        if (chmod(real(f->path), mode & 07777) != 0) return errno;
    }
    if (what & (ATIME | MTIME)) {
        if (!(what & ATIME)) t[0].tv_nsec = UTIME_OMIT; else if (!(what & ATIME_SET)) t[0].tv_nsec = UTIME_NOW;
        if (!(what & MTIME)) t[1].tv_nsec = UTIME_OMIT; else if (!(what & MTIME_SET)) t[1].tv_nsec = UTIME_NOW;
        if (utimensat(AT_FDCWD, real(f->path), t, 0) != 0) return errno;
    }
    return 0;
}

static int statfs_(void)
{
    struct fid *f = get_fid();
    struct statvfs v;
    if (short_) return EPROTO;
    if (!f) return EBADF;
    if (statvfs(f->gone ? "/" : real(f->path), &v) != 0) return errno;
    uint64_t unit = v.f_frsize ? v.f_frsize : v.f_bsize;
    put(0x01021997, 4);
    put(unit, 4);
    put(v.f_blocks, 8); put(v.f_bfree, 8); put(v.f_bavail, 8);
    put(v.f_files, 8); put(v.f_ffree, 8);
    put(0, 8);
    put(v.f_namemax ? v.f_namemax : 255, 4);
    return 0;
}

static int delete(const char *p, int directory)
{
    struct stat st;
    int e = look(p, &st, NULL);
    if (e) return e;
    if (directory && !S_ISDIR(st.st_mode)) return ENOTDIR;
    if (!directory && S_ISDIR(st.st_mode)) return EISDIR;
    if (is_disk(p)) return EBUSY;
    int is_open = 0;
    EACH(f) is_open |= f->open == 1 && !f->gone && !strcmp(f->path, p);
    if (is_open) {
        static unsigned number;
        static char aside[PATH_SIZE];
        int n = (int)(strrchr(p, '/') - p);
        do snprintf(aside, sizeof aside, "%.*s/%s%x-%x", n, p, HIDDEN, (unsigned)getpid(), ++number);
        while (look(aside, &st, NULL) == 0);
        if (rename(p, aside) == 0) {
            EACH(f) if (!f->gone && !strcmp(f->path, p)) f->hidden = 1;
            moved(p, aside);
            return 0;
        }
        if (errno != ENAMETOOLONG) return errno;        /* (then it goes at once) */
    }
    if ((directory ? rmdir(p) : unlink(p)) != 0) return errno;
    forget(p);
    return 0;
}

static int move(const char *from, const char *to)
{
    struct stat a, b;
    uint64_t x, y;
    int e = look(from, &a, &x), there = look(to, &b, &y) == 0;
    if (e) return e;
    if (is_disk(from) || is_disk(to)) return EBUSY;
    if (there && x == y) return 0;      /* two names of one file: nothing happens */
    if (there) keep(to);
    if (rename(from, to) != 0) return errno;
    if (there) forget(to);
    moved(from, to);
    return 0;
}

static int answer(int type)
{
    struct fid *f, *g;
    int e;
    uint32_t n;
    switch (type) {
    case T_VERSION: return version();
    case T_ATTACH: return attach();
    case T_WALK: return walk();
    case T_LOPEN: return lopen();
    case T_LCREATE: return lcreate();
    case T_READ: return read_file();
    case T_WRITE: return write_file();
    case T_READDIR: return read_directory();
    case T_GETATTR: return getattr();
    case T_SETATTR: return setattr();
    case T_STATFS: return statfs_();
    case T_FLUSH: return 0;               /* (one after the other: that one is long answered) */
    case T_CLUNK:
        if (!(f = get_fid())) return EBADF;
        drop(f);
        return 0;
    case T_REMOVE: {
        struct stat st;
        if (!(f = get_fid())) return EBADF;
        e = f->gone ? ENOENT : look(f->path, &st, NULL);
        strcpy(path, f->path);
        drop(f);
        return e ? e : delete(path, S_ISDIR(st.st_mode));
    }
    case T_UNLINKAT:
        e = get_path(get_fid(), path);
        n = get4();
        return short_ ? EPROTO : e ? e : delete(path, (n & 0x200) != 0);
    case T_RENAME:
        f = get_fid();
        e = get_path(get_fid(), path2);
        if (short_ || !f) return EBADF;
        if (e || f->gone || f->hidden) return e ? e : ENOENT;
        strcpy(path, f->path);
        return move(path, path2);
    case T_RENAMEAT:
        e = get_path(get_fid(), path);
        if (e) return e;
        e = get_path(get_fid(), path2);
        return e ? e : move(path, path2);
    case T_MKDIR:
        e = get_path(get_fid(), path);
        n = get4();
        if (e || short_) return e ? e : EPROTO;
        return mkdir(path, n & 07777) != 0 ? errno : put_file(path);
    case T_SYMLINK: {
        const char *t = text;
        size_t k = sizeof GUEST_FILES - 1;
        e = get_path(get_fid(), path);
        get_string(text);
        if (e || short_) return e ? e : EPROTO;
        if (!strncmp(t, GUEST_FILES, k) && (t[k] == '/' || !t[k])) t = t[k] ? t + k : "/";
        return symlink(t, path) != 0 ? errno : put_file(path);
    }
    case T_READLINK:
        if (!(f = get_fid())) return EBADF;
        if (f->gone) return ENOENT;
        if ((e = target(f->path, text))) return e;
        put_string(text);
        return 0;
    case T_LINK:
        f = get_fid();
        g = get_fid();
        e = get_path(f, path);
        if (e || !g) return e ? e : EBADF;
        if (g->gone || g->hidden) return ENOENT;
        return done(link(g->path, path));
    case T_MKNOD:
        e = get_path(get_fid(), path);
        n = get4();
        if (e || short_) return e ? e : EPROTO;
        if (S_ISFIFO(n)) return mkfifo(path, n & 07777) != 0 ? errno : put_file(path);
        if (!S_ISREG(n)) return EPERM;
        e = open(path, O_WRONLY | O_CREAT | O_EXCL, n & 07777);
        if (e < 0) return errno;
        close(e);
        return put_file(path);
    case T_FSYNC:
        if (!(f = get_fid())) return EBADF;
        if (f->open != 1) return 0;
        return (e = ready(f)) ? e : done(fsync(f->fd));
    case T_LOCK:                          /* Linux keeps its programs apart itself */
        put(0, 1);
        return 0;
    case T_GETLOCK: {
        get4();
        get(1);
        uint64_t start = get(8), length = get(8);
        uint32_t pid = get4();
        get_string(text);
        if (short_) return EPROTO;
        put(2, 1); put(start, 8); put(length, 8); put(pid, 4); put_string(text);
        return 0;
    }
    }
    return EOPNOTSUPP;
}

/* ---- The device --------------------------------------------------------------------------- */

static void work(struct device *d)
{
    static struct request r;
    int any = 0;
    while (queue_take(d, 0, &r)) {
        size_t n = request_read(&r, 0, in, sizeof in);
        if (n >= 7) {
            uint32_t size;
            memcpy(&size, in, 4);
            in_end = size < n ? size : n;
            in_at = 7;
            short_ = 0;
            out_at = 7;
            int e = answer(in[4]);
            out[4] = (uint8_t)(in[4] + 1);
            if (e) {
                out_at = 7;
                out[4] = 7;
                put(linux_errno(e), 4);
            }
            memcpy(out + 5, in + 5, 2);
            size = (uint32_t)out_at;
            memcpy(out, &size, 4);
            n = request_write(&r, 0, out, out_at);
        } else n = 0;
        queue_done(d, 0, &r, (uint32_t)n);
        any = 1;
    }
    if (any) device_interrupt(d);
}

static void reset(struct device *d) { (void)d; drop_all(); }

static struct device *the_device;

void files_end(void)
{
    pthread_mutex_lock(&the_device->lock);
    drop_all();
    pthread_mutex_unlock(&the_device->lock);
}

struct device *files_device(const char *disk)
{
    static struct __attribute__((packed)) { uint16_t size; char tag[sizeof FILES_TAG - 1]; } registers = { sizeof FILES_TAG - 1, "" };
    static struct device v = {
        .name = "file", .virtio_id = 9, .class_code = 0x018000, .queues = 1, .work = work, .reset = reset,
        .features = 1, .config = &registers, .config_size = sizeof registers,
    };
    struct stat st;
    memcpy(registers.tag, FILES_TAG, sizeof registers.tag);
    if (lstat(disk, &st) == 0) disk_id = file_id(disk, &st);
    umask(0);                           /* Linux has applied its own */
    return the_device = &v;
}
