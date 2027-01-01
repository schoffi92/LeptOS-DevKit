/*
 * mail.h - libmail.so: electronic mail (docs/mail.md): messages read and
 * written (MIME), servers (IMAP, SMTP), the copy kept here.
 *
 *   MailMsg *m = mail_parse(raw, n);
 *   printf("%s\n", mail_header(m, "Subject"));
 *   int body = mail_body(m, 0);
 *   char *text = body < 0 ? NULL : mail_part_text(m, body);
 *
 * All text is UTF-8. What the library allocates for the caller is freed
 * with free(). Nothing here has global state: a connection or a message
 * belongs to one thread at a time.
 */
#ifndef MAIL_H
#define MAIL_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Messages ------------------------------------------------------------- */

typedef struct MailMsg MailMsg;
MailMsg *mail_parse(const char *raw, size_t n);         /* anything; it may be cut off. NULL: no memory */
void     mail_free(MailMsg *m);
/* A header of the message, decoded, on one line; "" if it is not there. In
   those with addresses (From, To, Cc, Bcc, Reply-To, Sender) names are quoted
   where they need it: they are lists for mail_address. */
const char *mail_header(const MailMsg *m, const char *name);
time_t   mail_date(const MailMsg *m);                   /* 0: it does not say */

/* Its parts that hold something, in order: texts, pictures, files. */
typedef struct {
    const char *type;                   /* "text/plain", small letters */
    const char *name;                   /* the file's; "" */
    const char *id;                     /* Content-ID, without its < >; "" */
    int attachment;                     /* to be offered as a file, not shown */
} MailPart;
int      mail_parts(const MailMsg *m);
int      mail_part(const MailMsg *m, int i, MailPart *out);     /* -1: no such */
char    *mail_part_data(const MailMsg *m, int i, size_t *n);    /* decoded; a 0 after it */
char    *mail_part_text(const MailMsg *m, int i);               /* a text in UTF-8, lines ended by \n */
/* The part to read: the plain text, or (html) the HTML if there is one;
   else the other. -1: neither. */
int      mail_body(const MailMsg *m, int html);

/* ---- Addresses ------------------------------------------------------------ */

typedef struct { char name[128], address[256]; } MailAddress;
/* The i-th of "Ann <ann@x.org>, bob@y.org". 0, or -1: no more. */
int      mail_address(const char *list, int i, MailAddress *out);
/* The next one of a list: *list moves behind it. For all of a long list. */
int      mail_address_next(const char **list, MailAddress *out);
/* "Ann" <ann@x.org>, quoted if needed. */
void     mail_address_text(const MailAddress *a, char *out, size_t n);
int      mail_address_ok(const char *address);          /* it looks like one */

/* ---- Writing -------------------------------------------------------------- */

typedef struct {
    MailAddress from;
    const char *to, *cc, *bcc;          /* lists, as typed; NULL or "" */
    const char *subject, *body;
    const char *in_reply_to, *references;       /* with their < >; NULL */
    const char *const *files;           /* paths; ends with NULL. NULL: none */
    time_t date;                        /* 0: now */
} MailDraft;
/* The message, lines ended by \r\n. bcc: with its Bcc line, as a draft is
   kept; never so when it is sent. NULL: why says (a file, an address). */
char    *mail_write(const MailDraft *d, int bcc, size_t *n, char *why, size_t nwhy);

/* ---- Bits and pieces ------------------------------------------------------ */

char    *mail_to_utf8(const char *s, size_t n, const char *charset);    /* wrong or unknown: guessed */
char    *mail_decode_words(const char *header);         /* =?utf-8?q?...?= */
char    *mail_html_text(const char *html);              /* its text: paragraphs, lists, links */

/* ---- Servers -------------------------------------------------------------- */

enum { MAIL_TLS, MAIL_STARTTLS, MAIL_PLAIN };           /* PLAIN: only for a server on this computer */
typedef struct {
    char host[128];
    int port, security;
    char user[256], password[256];
} MailServer;

typedef struct MailImap MailImap;
/* This computer itself: localhost, 127.x.x.x, ::1. */
int      mail_host_local(const char *host);
/* Connected and logged in. NULL: why says, in English; errno is EACCES if the
   server refused the name or the password (asking again will not help). */
MailImap *imap_open(const MailServer *s, char *why, size_t nwhy);
void     imap_close(MailImap *c);
/* What went wrong last; imap_lost: the connection is gone. */
const char *imap_error(const MailImap *c);
int      imap_lost(const MailImap *c);

enum { MAIL_NONE, MAIL_INBOX, MAIL_SENT, MAIL_DRAFTS, MAIL_TRASH, MAIL_JUNK, MAIL_ARCHIVE, MAIL_ALL };
typedef struct {
    char name[256];                     /* UTF-8, as shown; levels apart by `separator` */
    char raw[256];                      /* the server's name for it */
    char separator;                     /* 0: none */
    int role;                           /* MAIL_INBOX...; NONE: an ordinary one */
    int closed;                         /* it holds only other folders */
} MailFolder;
int      imap_folders(MailImap *c, MailFolder **out);   /* how many, free(); -1 */
typedef struct { uint32_t messages, validity, next; } MailState;
int      imap_select(MailImap *c, const char *raw, MailState *out);     /* 0, -1 */
int      imap_create(MailImap *c, const char *name);    /* UTF-8 */

enum { MAIL_SEEN = 1, MAIL_ANSWERED = 2, MAIL_FLAGGED = 4, MAIL_DELETED = 8, MAIL_DRAFT = 16, MAIL_FILES = 32 };
typedef struct {                        /* a message in a list */
    uint32_t uid, size;
    int flags;                          /* MAIL_*; FILES: it has attachments (a guess, by its type) */
    int64_t date;
    char *from, *to, *subject;          /* decoded */
    char *id, *refs;                    /* Message-ID; References and In-Reply-To */
} MailHead;
void     mail_head_free(MailHead *h);   /* what it points to */
/* The heads of messages uid from..to (0: the last), each given to fn, which
   keeps it or frees it; it returns nonzero to stop. 0, -1. */
int      imap_heads(MailImap *c, uint32_t from, uint32_t to, int (*fn)(void *data, MailHead *h), void *data);
/* The uids there are, from..to, and their flags: arrays to free(). How many, or -1. */
int      imap_flags(MailImap *c, uint32_t from, uint32_t to, uint32_t **uids, int **flags);
char    *imap_message(MailImap *c, uint32_t uid, size_t *n);    /* raw; it stays unseen */
int      imap_search(MailImap *c, const char *text, uint32_t **uids);   /* in headers and text */
int      imap_mark(MailImap *c, const uint32_t *uids, int n, int flags, int on);
int      imap_move(MailImap *c, const uint32_t *uids, int n, const char *to);   /* raw name */
int      imap_delete(MailImap *c, const uint32_t *uids, int n); /* for good */
int      imap_append(MailImap *c, const char *folder, int flags, const char *raw, size_t n);
/* Wait until something changes in the folder, at most ms (IDLE; without it
   just asked). 1: something did, 0: nothing, -1. What changed after the last
   look but before imap_select is not noticed: compare its state. */
int      imap_wait(MailImap *c, int ms);
/* From another thread: imap_wait comes back soon. */
void     imap_wake(MailImap *c);
/* From another thread: what it does now ends at once, the connection lost. */
void     imap_abort(MailImap *c);

/* Send a message to everybody in the lists. 0, or -1: why says. */
int      smtp_send(const MailServer *s, const MailAddress *from, const char *const *lists, const char *raw, size_t n, char *why, size_t nwhy);

/* ---- The copy kept here --------------------------------------------------- */

/* A folder's messages in a directory: `index`, and UID.eml for each one
   read. A directory belongs to one process. */
typedef struct MailStore MailStore;
MailStore *store_open(const char *dir);                 /* made if needed. NULL: errno */
void     store_close(MailStore *s);                     /* saved first */
int      store_save(MailStore *s);                      /* 0, -1 */
uint32_t store_validity(const MailStore *s);
void     store_reset(MailStore *s, uint32_t validity);  /* forget everything: the server counts anew */
int      store_count(const MailStore *s);
MailHead *store_head(MailStore *s, int i);              /* by uid, the oldest first */
int      store_find(const MailStore *s, uint32_t uid);  /* its place, -1 */
int      store_add(MailStore *s, MailHead *h);          /* takes it; replaces one with its uid */
void     store_remove(MailStore *s, uint32_t uid);
void     store_mark(MailStore *s, uint32_t uid, int flags, int on);
char    *store_message(MailStore *s, uint32_t uid, size_t *n);  /* NULL: not here */
int      store_put(MailStore *s, uint32_t uid, const char *raw, size_t n);
/* Make it like the server's folder, which is selected (state). news: how
   many came that were not there and not seen. 0, -1 (the connection's). */
int      store_sync(MailStore *s, MailImap *c, const MailState *state, int *news);

#ifdef __cplusplus
}
#endif
#endif
