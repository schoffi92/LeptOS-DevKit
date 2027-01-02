/* store.h - the sources, their indexes, and what is installed: read by
   scpt, the window and software-root; only software-root writes. */
#ifndef SOFTWARE_STORE_H
#define SOFTWARE_STORE_H

#include "common.h"

#define SOURCES   "/etc/software/sources"       /* NAME.conf */
#define STATE     "/var/lib/software"           /* installed/, serial/, previous/, work/ */
#define PREFIX    "/usr/local"
#define PKG_DIR   "/var/lib/pkg"                /* pkg's NAME.lapp */
#define INDEX_MAX (32u << 20)
#define TREE_MAX  20000                         /* files of one app in PREFIX */

/* A path of the system. For the tests on another system (built with
   -DSW_TEST) they are below $SW_ROOT; else always /. */
const char *sys_path(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

struct source {
    char name[32];                      /* also the "id" in its index */
    char title[80], url[300];
    char type[8];                       /* "packs" or "git" */
    char app_key[64], system_key[64];   /* minisign, one line; "": none */
    char branch[80], tag[80], tags[80]; /* git: one of them; tags: a pattern */
    char ssh_key[400];                  /* git: whose signature is asked for */
    int on;
};

/* Text of a .conf: 0, or 1 and why is filled. */
int source_parse(const char *text, struct source *s, char *why, size_t size);
char *source_text(const struct source *s);              /* malloc'ed */
int source_read(const char *name, struct source *s);    /* 0, or told */
/* All of them, by name, malloc'ed. */
int source_list(struct source **v);
int url_ok(const char *url);            /* https, or http on this computer */

/* An index that counts: signed with the source's key, its own id and serial,
   and in time. NULL: told (why, if not NULL, gets it instead). late: an
   index out of date is given too, and *late is 1. */
cJSON *index_load(const struct source *s, const char *file, int *late, char *why, size_t size);
const cJSON *index_app(const cJSON *index, const char *name);

/* What was installed from a source; NULL if nothing is by this name. An app
   that came with LeptOS, or that pkg installed, counts too if the key of one
   of the sources signed it: it is that source's then. */
cJSON *installed_read(const char *name);
/* An app that somebody removed with pkg since: recorded, but not there. */
int removed_since(const cJSON *rec);
/* installed_read, without those. */
cJSON *installed_now(const char *name);
int installed_list(char names[][32], int max);
/* The file of the pack that pkg has by this name, or NULL. */
const char *pack_file(const char *name);
/* Its version: 1, or 0. */
int pack_version(const char *name, char *version, size_t size);

void os_version(char *v, size_t size);  /* VERSION_ID */
/* Does this app run on our LeptOS? An app's "needs_os" is the oldest it runs
   on, its "last_os", if any, the last ("2027": all of that year's). Apps
   run on every later LeptOS of the same year; on another year's they may. */
enum { OS_FITS, OS_MAYBE, OS_TOO_OLD, OS_TOO_NEW };
int os_fit(const cJSON *app);

/* A file or link below PREFIX. */
struct item { char *path, *link; char sha[65]; unsigned mode; };
struct items { struct item *v; int n, room; };
struct item *items_add(struct items *l, const char *path);
struct item *items_find(const struct items *l, const char *path);
void items_free(struct items *l);
int prefix_path(const char *p);                         /* may be put there */
int link_ok(const char *path, const char *target);      /* stays in there */
void items_of(const cJSON *rec, struct items *l);

/* Are the folders above dir/p, as far as they are there, real ones? A link
   among them could lead anywhere. */
int real_way(const char *dir, const char *p);

/* What the password prompt says is installed, "a,b,c": scpt names it, and
   software-root checks that it is so. */
void names_label(char *out, size_t size, const char *const *names, int n);

/* A folder as one file, and back: how files built by the user reach root. */
int tree_pack(const char *dir, const char *file, struct items *l);
int tree_unpack(const char *file, const char *dir, struct items *l);

#endif
