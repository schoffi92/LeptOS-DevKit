/* passwd.h - the password file: two VNC passwords at most, the second for
   viewers that may only watch, as vncpasswd's files are elsewhere (8 bytes
   each, DES with a key everyone knows: only its mode protects the file). */
#pragma once
#define PASSWD_FILE "/etc/vncd/passwd"
#define PASSWD_MAX 8                    /* VNC's limit: the rest is ignored */

/* How many it holds (1 or 2), or 0: *why says what is wrong. */
int passwd_load(const char *path, char full[PASSWD_MAX + 1], char view[PASSWD_MAX + 1],
                const char **why);
/* view NULL: none. 0, or -1 (errno). Makes the file's folder too. */
int passwd_save(const char *path, const char *full, const char *view);
