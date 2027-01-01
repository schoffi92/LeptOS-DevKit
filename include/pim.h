/*
 * pim.h - libpim.so: calendars and contacts (docs/pim.md): iCalendar and
 * vCard read and written, events that repeat, alarms, a copy kept here,
 * servers (CalDAV, CardDAV).
 *
 *   PimNode *f = pim_parse(text, n);
 *   const PimNode *cal = pim_child(f, "VCALENDAR");
 *   pim_occurrences(cal, from, to, show, NULL);
 *
 * All text is UTF-8. What the library allocates for the caller is freed
 * with free(), nodes with pim_free. A node, a store or an account belongs
 * to one thread at a time.
 */
#ifndef PIM_H
#define PIM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Files as trees -------------------------------------------------------- */

/* A line: NAME;PARAM=VALUE:VALUE. Names are in capitals. */
typedef struct PimProp PimProp;
struct PimProp {
    char *name, *group;                 /* group: "item1" of "item1.EMAIL"; NULL */
    char *value;                        /* as written: pim_text undoes its backslashes */
    char **params;                      /* name, value, name, value... */
    int nparams;                        /* pairs */
    PimProp *next;
};
/* BEGIN:NAME ... END:NAME. */
typedef struct PimNode PimNode;
struct PimNode {
    char *name;
    PimProp *props;
    PimNode *parent, *child, *next;
};

/* A file: a node named "" with the VCALENDARs or VCARDs in it. What is
   wrong in it is left out. NULL: memory ran out. */
PimNode *pim_parse(const char *s, size_t n);
void     pim_free(PimNode *n);                          /* taken out of its parent, too */
char    *pim_write(const PimNode *n, size_t *size);     /* lines folded, ended by \r\n */
PimNode *pim_copy(const PimNode *n);                    /* without a parent */
PimNode *pim_new(PimNode *parent, const char *name);    /* the last child; parent NULL: alone */
void     pim_adopt(PimNode *parent, PimNode *n);        /* n becomes its last child */
PimNode *pim_child(const PimNode *n, const char *name); /* the first so named; NULL */
PimNode *pim_next(const PimNode *n, const char *name);  /* the next brother so named */

PimProp *pim_prop(const PimNode *n, const char *name);  /* NULL: none (or n is NULL) */
PimProp *pim_prop_next(const PimProp *p);               /* the next with its name */
const char *pim_value(const PimNode *n, const char *name);      /* as written; "" */
const char *pim_param(const PimProp *p, const char *name);      /* "" */
char    *pim_text(const PimProp *p);                    /* its text; "" for NULL */
char    *pim_text_of(const PimNode *n, const char *name);       /* the same, by name */
char    *pim_field(const PimProp *p, int i);            /* the i-th between ; as text: N, ADR, ORG */
int      pim_has_type(const PimProp *p, const char *type);      /* TYPE=home,pref */

PimProp *pim_add(PimNode *n, const char *name, const char *value);      /* one more, as written */
PimProp *pim_set(PimNode *n, const char *name, const char *value);      /* the only one; value NULL: none */
PimProp *pim_set_text(PimNode *n, const char *name, const char *text);  /* NULL or "": none */
PimProp *pim_add_text(PimNode *n, const char *name, const char *text);
void     pim_set_param(PimProp *p, const char *name, const char *value);        /* NULL: none */
void     pim_remove(PimNode *n, PimProp *p);
char    *pim_escape(const char *text);

/* ---- Times ------------------------------------------------------------------ */

/* What a clock shows, and where that clock is. */
typedef struct {
    int64_t clock;                      /* seconds since 1970-01-01 0:00 by that clock */
    int date;                           /* a day, without a time */
    char zone[64];                      /* "Europe/Budapest", "UTC"; "": wherever one is */
} PimTime;

/* 0, or -1: it is no time. */
int      pim_time(const PimProp *p, PimTime *t);
int      pim_time_parse(const char *s, const char *zone, PimTime *t);   /* "20261230T190000Z" */
PimProp *pim_set_time(PimNode *n, const char *name, const PimTime *t);  /* a zone goes into the calendar, too */
/* The moment (seconds since 1970, UTC). cal: where zones are described that
   we do not know; it may be NULL. */
int64_t  pim_moment(const PimNode *cal, const PimTime *t);
/* What the clock in a zone shows at a moment; zone NULL or "": here. */
int64_t  pim_clock(int64_t moment, const char *zone);
int64_t  pim_clock_in(const PimNode *cal, int64_t moment, const char *zone);     /* the same; cal: as in pim_moment */
int64_t  pim_from_clock(int64_t clock, const char *zone);
const char *pim_here(void);             /* the system's zone */
void     pim_date(int64_t clock, int *year, int *month, int *day);
int64_t  pim_day(int year, int month, int day);         /* its 0:00, as a clock; months and days may be over */
int      pim_weekday(int64_t clock);                    /* 0: Monday */
int      pim_duration(const char *s, int64_t *seconds); /* "-PT15M"; 0, -1 */

/* ---- Events ----------------------------------------------------------------- */

typedef struct {
    int64_t start, end;                 /* moments; all_day: 0:00 here, end is the day after */
    int all_day;
    int64_t original;                   /* where the rule has it (a moment): differs in one that was moved */
    int repeats;                        /* one of many */
    const PimNode *event;               /* the VEVENT it is described in */
} PimOccur;
/* What happens from..to in a VCALENDAR (which may hold several events), each
   given to fn, which returns nonzero to stop; not in order. */
int      pim_occurrences(const PimNode *cal, int64_t from, int64_t to, int (*fn)(void *data, const PimOccur *o), void *data);
/* The event of the series; NULL: there are only exceptions (one was invited
   to a single day of it). */
PimNode *pim_master(const PimNode *cal);

typedef struct {
    int freq;                           /* 0: none; 'Y', 'M', 'W', 'D', 'H', 'm' (minutes) */
    int interval, count;                /* count 0: no such end */
    int has_until; PimTime until;
    int wkst;                           /* 0: Monday */
    int nday; struct { int nth, day; } day[56];         /* BYDAY; nth 0: every one */
    int nmonth; int8_t month[12];
    int nmday; int8_t mday[62];
    int nyday; int16_t yday[62];
    int nweek; int8_t week[53];
    int npos; int16_t pos[32];
    int nhour; int8_t hour[24];
    int nminute; int8_t minute[60];
} PimRule;
int      pim_rule(const char *s, PimRule *r);           /* RRULE's; 0, -1: not understood */

/* The i-th alarm of an event: seconds from its start (before: negative), or
   the moment itself. 0, or -1: no more. */
typedef struct { int64_t seconds; int from_end, absolute; } PimAlarm;
int      pim_alarm(const PimNode *event, int i, PimAlarm *a);
void     pim_set_alarm(PimNode *event, int minutes);    /* only this one, before the start; -1: none */

/* Something was changed: its version, its time. A new one gets its UID. */
void     pim_touch(PimNode *event);
void     pim_new_uid(char out[40]);
PimNode *pim_new_calendar(void);                        /* a VCALENDAR alone */
/* One of a series: taken out of it (0, -1), or as an event of its own in the
   calendar, to be changed (NULL: no memory). */
int      pim_leave_out(PimNode *cal, const PimOccur *o);
PimNode *pim_exception(PimNode *cal, const PimOccur *o);
/* The series ends before this one. */
int      pim_end_before(PimNode *cal, const PimOccur *o);

/* ---- The copy kept here ------------------------------------------------------- */

enum { PIM_CALENDAR, PIM_CONTACTS };
enum { PIM_CHANGED = 1, PIM_DELETED = 2 };      /* not yet on the server */
typedef struct {
    char *href, *etag;                  /* the server's; "" : it does not have it */
    int flags;
    uint32_t rev;                       /* counts our changes */
    char *text;                         /* the file */
    PimNode *node;                      /* the same, parsed: its VCALENDAR or VCARD; NULL: unreadable */
} PimItem;
typedef struct {
    int kind, readonly, hidden;
    char name[128];
    char color[8];                      /* "#3F6FB0" */
    char url[512];                      /* the server's; "": only here */
    char account[32];                   /* its account's id; "" */
    char token[512];                    /* the server's state when it was last asked */
    int nitems;
    PimItem *items;
} PimStore;
/* A directory of its own. A file in it is written whole or not at all; more
   programs than one may have it open: pim_store_changed says that another
   wrote. NULL: errno (create: made if it is not there). */
PimStore *pim_store_open(const char *dir, int kind, int create);
void     pim_store_close(PimStore *s);
int      pim_store_changed(PimStore *s);
int      pim_store_reload(PimStore *s);                 /* 1: read anew, 0: it was the same */
/* Change something; written at once, onto what others wrote meanwhile. 0,
   or -1: errno. The items may be others afterwards. */
int      pim_store_put(PimStore *s, const char *uid, const PimNode *node);      /* replaces the one with this UID */
int      pim_store_delete(PimStore *s, const char *uid);
int      pim_store_save(PimStore *s);                   /* its name, colour and so on */
/* Many changes, written once at the end (0, -1). No other program writes meanwhile. */
int      pim_store_begin(PimStore *s);
int      pim_store_end(PimStore *s);
/* What a file holds, each event or card an item of its own; how many, -1.
   One that is there already (its UID) is replaced. */
int      pim_import(PimStore *s, const PimNode *file);
char    *pim_export(const PimStore *s, size_t *n);      /* everything, as one file */
PimItem *pim_store_find(PimStore *s, const char *uid);

/* ---- Servers -------------------------------------------------------------------- */

typedef struct {
    char id[32];
    char name[128];
    char url[512];                      /* https only; http for a server on this computer */
    char contacts[512];                 /* where the address books are, if elsewhere; "" */
    char user[256], password[256];
} PimAccount;
typedef struct {
    int kind, readonly;
    char name[128], color[8], url[512];
} PimCollection;
/* What an account has: calendars and address books, an array to free(). How
   many, or -1: why says. */
int      pim_discover(const PimAccount *a, PimCollection **out, char *why, size_t nwhy);
/* Send our changes, take theirs. dir: a store's. Where both changed the same
   item, the server's stays and ours is kept as a second one, without its
   guests. 1: something
   changed here, 0: nothing did, -1: why says; -2: another program is at it. */
int      pim_sync(const char *dir, int kind, const PimAccount *a, char *why, size_t nwhy);

/* The user's own: ~/.config/pim/accounts, ~/.local/share/pim/<kind>/<id>. */
int      pim_accounts(PimAccount **out);                /* how many; free() */
int      pim_accounts_save(const PimAccount *a, int n); /* 0, -1 */
int      pim_store_dirs(int kind, char ***out);         /* each a path; free() the array alone */
char    *pim_new_store_dir(int kind);                   /* not made yet */

#ifdef __cplusplus
}
#endif
#endif
