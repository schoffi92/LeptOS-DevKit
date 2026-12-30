#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Time zones (docs/settings.md, "Date and Time").
 *
 * The system's zone is named in /etc/timezone ("Europe/Budapest"; UTC if
 * the file is missing). /usr/share/zoneinfo/zones.txt (tools/mkzones.sh)
 * gives each zone's POSIX TZ rule, the form the C library takes in TZ:
 *
 *     CET-1CEST,M3.5.0,M10.5.0/3
 *
 * standard time is CET, one hour east of UTC (POSIX counts the other
 * way); summer time is CEST, an hour more (the default), from the last
 * (5) Sunday (0) of March, 2:00 (the default) local time, to the last
 * Sunday of October, 3:00 summer time. The login greeter puts the rule in
 * the session's TZ, so POSIX programs' localtime follows it; native
 * programs (the tray's clock, Clock) compute with tz_offset.
 */

#define TZ_SYSTEM_FILE "/etc/timezone"
#define TZ_ZONES_FILE  "/usr/share/zoneinfo/zones.txt"
#define TZ_NAME_MAX    64               /* "America/Argentina/ComodRivadavia" */
#define TZ_RULE_MAX    64

/* The rule of zone `name` from zones.txt: 0, or -1 if there is no such zone. */
int tz_lookup(const char *name, char *rule, size_t cap);

/* The system's zone (/etc/timezone) and its rule. Falls back to UTC and
   "UTC0" (and returns -1) if the file is missing or names no known zone. */
int tz_system(char *name, size_t name_cap, char *rule, size_t rule_cap);

/* The rule as the C library (newlib's tzset) reads it into TZ. newlib
   cannot take a change time below 0 (Greenland's "M3.5.0/-1": an hour
   before Sunday starts): such a time becomes 0, so that one change comes
   an hour late in POSIX programs. Every other rule is copied as it is. */
void tz_libc_rule(const char *rule, char *out, size_t cap);

/* Is `name` a well-formed zone name (letters, digits, '/', '_', '-', '+')? */
int tz_name_ok(const char *name);

/* A parsed rule. Offsets are seconds EAST of UTC (CET: +3600). */
struct tz_rule {
    int32_t std_offset, dst_offset;
    int has_dst;
    struct tz_change {
        char kind;                      /* 'M' month.week.day, 'J' Julian 1-365, 'D' day 0-365 */
        int16_t month, week, day;       /* M: 1-12, 1-5 (5 = last), 0-6 (Sunday = 0) */
        int16_t yday;                   /* J, D */
        int32_t time;                   /* seconds after local midnight (may be < 0 or > 24 h) */
    } start, end;
    char std_name[12], dst_name[12];
};

/* 0, or -1 if the rule is not a POSIX TZ rule this understands. */
int tz_parse(const char *rule, struct tz_rule *r);

/* Seconds east of UTC at the moment `utc` (seconds since 1970, UTC);
   *dst (if not NULL) says whether summer time applies then. */
int32_t tz_offset(const struct tz_rule *r, int64_t utc, int *dst);

/* The zone's abbreviation at that moment ("CEST", "+0330"). */
const char *tz_abbrev(const struct tz_rule *r, int dst);

/* Seconds since 1970 of a calendar time in UTC (the real-time clock's). */
int64_t tz_unix(int year, int month, int day, int hour, int minute, int second);

/* The moment `utc` as local time, in the system's zone (read again every
   30 seconds): seconds since 1970 as intl_time_from_unix wants them, to
   show a file's time. */
int64_t tz_local(int64_t utc);

/* ---- lib/tzclock.c: for clocks on the screen (native programs) ---- */

struct intl_time;
/* The local time now: the rtc driver's time (UTC) in the system's zone.
   The zone is read again every 30 seconds, so a clock follows a change
   (timezone, Settings) at once; with `follow_locale` set, the user's
   language and 12/24 hours too (the locale file): a program that chose
   its language itself passes 0. 0, or -1 if there is no clock. */
int tz_clock_now(struct intl_time *it, int follow_locale);

#ifdef __cplusplus
}
#endif
