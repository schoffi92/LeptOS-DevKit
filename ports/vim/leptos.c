/* leptos.c - what Vim calls and LeptOS's libc lacks, linked into Vim, and
 * the unpacking of its runtime files.
 *
 * leptos_stat, leptos_lstat: stat with the whole number of a file.
 * vim_leptos_start: the runtime files. A pack holds at most 256 files, and
 *   they are some 2500: the pack carries them as one archive,
 *   share/vim/runtime.tar.gz, beside share/vim/runtime.id, which names that
 *   archive (a hash of it). The first run unpacks it into
 *   ~/.cache/vim-<id>: a new pack gets a folder of its own.
 * fchown: left undone (as for a user who may not); Vim then keeps to the
 *   permissions that are safe with the file's present owner.
 * posix_stack_size: a LeptOS program starts on 16 KiB of stack without it. */

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <zlib.h>
#ifdef __LeptOS__
#include <lept/fs.h>

const size_t posix_stack_size = 8 * 1024 * 1024;

/* ---- stat ---------------------------------------------------------------
 * LeptOS's tells only the lower 16 bits of a file's number, too few to tell
 * files apart (Vim would take one for a buffer of another). The file system
 * server knows all of it: the upper bits, and which volume it is on, go into
 * st_dev, so that st_dev and st_ino together say which file it is. */
static int whole(const char *path, struct stat *st, int follow)
{
    struct fs_stat fs;
    char full[2 * PATH_MAX];
    size_t n = 0;
    int e = errno;

    if ((follow ? stat(path, st) : lstat(path, st)) < 0)
        return -1;
    if (*path != '/') {
        if (!getcwd(full, PATH_MAX))
            return errno = e, 0;
        n = strlen(full);
        full[n++] = '/';
    }
    if (strlen(path) < sizeof full - n) {
        strcpy(full + n, path);
        if ((follow ? fs_stat(full, &fs) : fs_lstat(full, &fs)) >= 0)
            st->st_dev = (dev_t)((fs.inode >> 16) ^ (fs.volume * 40503));
    }
    errno = e;
    return 0;
}

int leptos_stat(const char *path, struct stat *st) { return whole(path, st, 1); }
int leptos_lstat(const char *path, struct stat *st) { return whole(path, st, 0); }

int fchown(int fd, uid_t uid, gid_t gid)
{
    (void)fd, (void)uid, (void)gid;
    errno = EPERM;
    return -1;
}
#endif

/* ---- The runtime files --------------------------------------------------- */

#ifndef VIM_SHARE
#define VIM_SHARE "/apps/vim/share/vim"     /* the test has its own */
#endif

static int make_dirs(char *path)            /* all of the folders of path */
{
    for (char *p = path + 1; (p = strchr(p, '/')) != NULL; p++) {
        *p = '\0';
        int bad = mkdir(path, 0755) != 0 && errno != EEXIST;
        *p = '/';
        if (bad)
            return -1;
    }
    return 0;
}

static void remove_all(const char *dir)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    struct stat st;
    char path[PATH_MAX];

    if (d) {
        while ((e = readdir(d)) != NULL) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
                continue;
            snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
            if (lstat(path, &st) == 0 && S_ISDIR(st.st_mode))
                remove_all(path);
            else
                unlink(path);
        }
        closedir(d);
    }
    rmdir(dir);
}

/* A ustar archive with only files, in folders below dir. */
static int unpack(const char *archive, const char *dir)
{
    gzFile f = gzopen(archive, "rb");
    char h[512], buf[8192], path[PATH_MAX], made[PATH_MAX] = "";
    int ok = 0;

    if (!f)
        return 0;
    gzbuffer(f, 65536);
    while (gzread(f, h, 512) == 512) {
        if (!*h) {
            ok = 1;
            break;
        }
        h[99] = h[499] = h[135] = '\0';
        if (h[156] != '0' || h[0] == '/' || strstr(h, ".."))
            break;
        if (snprintf(path, sizeof path, "%s/%s%s%s", dir, h + 345, h[345] ? "/" : "", h)
                >= (int)sizeof path)
            break;
        size_t dirlen = strrchr(path, '/') - path;
        if (strncmp(path, made, dirlen) || made[dirlen]) {
            if (make_dirs(path) != 0)
                break;
            memcpy(made, path, dirlen);
            made[dirlen] = '\0';
        }
        unsigned long size = strtoul(h + 124, NULL, 8), left = size;
        FILE *o = fopen(path, "wb");
        if (!o)
            break;
        while (left) {
            unsigned n = left < sizeof buf ? left : sizeof buf;
            if (gzread(f, buf, n) != (int)n || fwrite(buf, 1, n, o) != n)
                break;
            left -= n;
        }
        if (fclose(o) != 0 || left)
            break;
        unsigned pad = -size & 511;
        if (pad && gzread(f, buf, pad) != (int)pad)
            break;
    }
    gzclose(f);
    return ok;
}

void vim_leptos_start(void)
{
    char cache[PATH_MAX - 300], to[PATH_MAX - 100], tmp[PATH_MAX], id[33] = "0";
    const char *home = getenv("HOME");
    struct dirent *e;
    FILE *f;
    DIR *d;

    if (getenv("VIMRUNTIME") || access(VIM_SHARE "/runtime.tar.gz", R_OK) != 0)
        return;
    if ((f = fopen(VIM_SHARE "/runtime.id", "r")) != NULL) {
        if (!fgets(id, sizeof id, f) || strspn(id, "0123456789abcdef\n") != strlen(id))
            strcpy(id, "0");
        id[strcspn(id, "\n")] = '\0';
        fclose(f);
    }
    if (home && *home)
        snprintf(cache, sizeof cache, "%s/.cache", home);
    else        /* no home: a folder of this user's own, not one shared in /tmp */
        snprintf(cache, sizeof cache, "/tmp/vim-cache-%lu", (unsigned long)getuid());
    snprintf(to, sizeof to, "%s/vim-%s", cache, id);
    if (access(to, F_OK) != 0) {
        /* Beside it, then renamed into place: whole or not at all, and
         * another Vim may be doing the same. */
        fprintf(stderr, "vim: unpacking its runtime files into %s\n", to);
        snprintf(tmp, sizeof tmp, "%s.tmp-%ld", to, (long)getpid());
        if (unpack(VIM_SHARE "/runtime.tar.gz", tmp) && rename(tmp, to) == 0) {
            /* The folders of earlier packs: theirs are gone. Only folders
             * this made, by their name (vim- and the 16 digits of
             * runtime.id): "vim-swap" or a link is the user's. */
            if ((d = opendir(cache)) != NULL) {
                while ((e = readdir(d)) != NULL)
                    if (!strncmp(e->d_name, "vim-", 4) && strlen(e->d_name) == 4 + 16
                            && strspn(e->d_name + 4, "0123456789abcdef") == 16
                            && strcmp(e->d_name + 4, id) && e->d_type == DT_DIR) {
                        snprintf(tmp, sizeof tmp, "%s/%s", cache, e->d_name);
                        remove_all(tmp);
                    }
                closedir(d);
            }
        } else {
            int err = errno;
            remove_all(tmp);
            if (access(to, F_OK) != 0) {    /* (else another Vim's got there first) */
                fprintf(stderr, "vim: could not unpack them: %s\n", strerror(err));
                return;
            }
        }
    }
    setenv("VIMRUNTIME", to, 1);
}
