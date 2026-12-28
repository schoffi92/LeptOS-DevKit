/* passwd.c - the password file: see passwd.h. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "passwd.h"

/* LibVNCServer's own, from its crypto.h (not installed). */
int encrypt_rfbdes(void *out, int *out_len, const unsigned char key[8], const void *in, const size_t in_len);
int decrypt_rfbdes(void *out, int *out_len, const unsigned char key[8], const void *in, const size_t in_len);

static const unsigned char fixed_key[8] = { 23, 82, 107, 6, 35, 78, 88, 7 };

int passwd_load(const char *path, char full[PASSWD_MAX + 1], char view[PASSWD_MAX + 1],
                const char **why)
{
    unsigned char raw[16];
    struct stat st;
    int fd = open(path, O_RDONLY), len;
    if (fd < 0) { *why = strerror(errno); return 0; }
    if (fstat(fd, &st) != 0) { *why = strerror(errno); close(fd); return 0; }
    if (st.st_uid != geteuid() || (st.st_mode & 077)) {
        *why = "others can read or change it (it should be the server's user's, mode 600)";
        close(fd);
        return 0;
    }
    int n = read(fd, raw, sizeof raw);
    close(fd);
    if (n != 8 && n != 16) { *why = "not a VNC password file"; return 0; }
    memset(full, 0, PASSWD_MAX + 1);
    memset(view, 0, PASSWD_MAX + 1);
    decrypt_rfbdes(full, &len, fixed_key, raw, 8);
    if (n == 16) decrypt_rfbdes(view, &len, fixed_key, raw + 8, 8);
    if (!full[0] || (n == 16 && !view[0])) { *why = "it holds an empty password"; return 0; }
    return n / 8;
}

int passwd_save(const char *path, const char *full, const char *view)
{
    unsigned char raw[16] = { 0 }, out[16];
    char tmp[512], dir[512];
    int len, n = view ? 16 : 8;
    memcpy(raw, full, strnlen(full, PASSWD_MAX));
    if (view) memcpy(raw + 8, view, strnlen(view, PASSWD_MAX));
    encrypt_rfbdes(out, &len, fixed_key, raw, 8);
    if (view) encrypt_rfbdes(out + 8, &len, fixed_key, raw + 8, 8);

    snprintf(dir, sizeof dir, "%s", path);
    char *slash = strrchr(dir, '/');
    if (slash && slash != dir) {
        *slash = '\0';
        if (mkdir(dir, 0700) != 0 && errno != EEXIST) return -1;
    }
    /* A new file beside it, then a rename: never half a password file. */
    if (snprintf(tmp, sizeof tmp, "%s.new", path) >= (int)sizeof tmp) { errno = ENAMETOOLONG; return -1; }
    unlink(tmp);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) return -1;
    int ok = write(fd, out, n) == n;
    if (close(fd) != 0) ok = 0;
    if (ok && rename(tmp, path) == 0) return 0;
    int e = errno;
    unlink(tmp);
    errno = e;
    return -1;
}
