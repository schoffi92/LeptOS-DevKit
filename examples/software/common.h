/* common.h - what scpt, mkrepo and the window share. */
#ifndef SOFTWARE_COMMON_H
#define SOFTWARE_COMMON_H

#include <cJSON.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/types.h>

extern const char *program;             /* the name said() puts first */

/* Say something on stderr: "scpt: WHAT: ...". Returns 1, for "return say()". */
int say(const char *what, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void *must(void *p);                    /* p, or the end: no memory */
char *dup_text(const char *s);

/* A path (at most 511 characters) in one of 16 buffers, used in turn. */
const char *path(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* A whole file, with a 0 after it (malloc'ed); NULL with errno. At most
   max bytes, else EFBIG. */
char *read_file(const char *p, size_t max, size_t *size);
/* Written beside its place, synced, then renamed over it. 0, or told. */
int write_file(const char *p, const void *data, size_t n, mode_t mode);
int copy_file(const char *from, const char *to, mode_t mode);
int make_dirs(const char *p, mode_t mode);      /* also those above it */
int remove_tree(const char *p);         /* links are removed, not followed */

int hash_file(const char *p, char hex[65]);     /* SHA-256; 0, or errno set */

/* One word of a name: letters, digits, "._+-", not starting with a dot. */
int plain_name(const char *s);
/* "a/b/c" of plain names (a dot may start one): no "..", nothing empty. */
int plain_path(const char *s);

/* Versions by their numbers: 2027.1 < 2027.1a < 2027.1b < 2027.2 < 2027.10.
   What comes before a release is older than it: 2.0-beta < 2.0-rc1 < 2.0. */
int version_cmp(const char *a, const char *b);

/* Run argv (found on PATH) and wait: its exit status, 128 + a signal, or 127.
   in: the folder to run in, or NULL. out: where its stdout goes: -1, ours;
   -2, nowhere, with stderr too; else a descriptor, with stderr too. */
int run(const char *in, int out, char *const argv[]);
#define RUN(in, out, ...) run(in, out, (char *const[]){ __VA_ARGS__, NULL })
/* Its stdout, at most max bytes (malloc'ed); NULL unless it ended with 0. */
char *run_text(const char *in, size_t max, char *const argv[]);

/* JSON: a member's text, or "" ; a flag; a number, or 0. */
const char *text_of(const cJSON *o, const char *key);
int flag_of(const cJSON *o, const char *key);
double number_of(const cJSON *o, const char *key);

/* An entry of a zip (stored or deflated), malloc'ed with a 0 after it; NULL
   if there is none, or it is damaged or over max. */
char *zip_entry(const char *zip, const char *name, size_t max, size_t *size);
/* "libfoo.so.1.2.0", a library pack's file, is there as "libfoo.so.1", its
   soname, too: cut to that, in place. */
void cut_to_soname(char *name);
/* Every name in it, one after the other to each(); 0, or 1 if damaged. */
int zip_names(const char *zip, void (*each)(const char *name, void *ctx), void *ctx);

/* A minisign public key as text: the line of 56 characters. 0 if s is none;
   id: its 16 hexadecimal digits, as minisign prints them. */
int key_id(const char *s, char id[17]);
/* The key line of a .pub file, or of a key given as such, into out. */
int key_line(const char *file_or_key, char out[64]);
/* Does FILE.minisig (or sig) sign file with this key? The trusted comment is
   put into comment. 1 yes, 0 no. Runs minisign. */
int signed_by(const char *file, const char *sig, const char *key, char *comment, size_t size);

/* A pack or a patch: is its SHA256SUMS signed with this key? 1 yes, 0 no, -1:
   it has no signature. The trusted comment is put into comment. */
int zip_signed(const char *zip, const char *key, char *comment, size_t size);

/* The desktop starts programs with no environment: HOME and PATH, if missing. */
void set_environment(void);

#endif
