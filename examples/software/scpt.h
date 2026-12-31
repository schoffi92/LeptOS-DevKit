/* scpt.h - what the parts of scpt share. */
#ifndef SOFTWARE_SCPT_H
#define SOFTWARE_SCPT_H

#include "store.h"

extern int plain;                       /* --plain: lines for a program */
extern int yes;                         /* -y */

const char *cache(const char *fmt, ...) __attribute__((format(printf, 1, 2)));  /* ~/.cache/software/... */
int ask(const char *question);          /* 1: yes */
/* software-root with these words, through sudo: 0 if it did it. */
int as_root(int n, const char *const *words);
#define ROOT(...) as_root((int)(sizeof((const char *[]){ __VA_ARGS__ }) / sizeof(char *)), \
                          (const char *const[]){ __VA_ARGS__ })

/* gitsrc.c */
int git_refresh(const struct source *s);
/* Something newer than what is installed: 1, and its version and ref. */
struct git_state { char commit[41], ref[100], version[32], was[41], was_version[32], odd[200]; int changes; };
int git_state(const struct source *s, struct git_state *g);
int git_log(const struct source *s, const struct git_state *g);
int git_install(const struct source *s, int again);
#endif
