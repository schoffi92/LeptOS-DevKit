#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * libintl.h - message translation, gettext-compatible (lib/intl.c).
 *
 * A program's text stays English in its source, marked for translation:
 *
 *     #include <libintl.h>
 *     #define _(s) gettext(s)
 *
 *     textdomain("filer");                 // once, at the start
 *     gfx_button(w, _("Open"));
 *     snprintf(b, sizeof b, ngettext("%d file", "%d files", n), n);
 *     pgettext("menu", "Open");            // the same words, another meaning
 *
 * The English text is the key. Translations live in catalogs (.mo files,
 * compiled from .po files by msgfmt), one per language and domain:
 *
 *     <dir>/<lang>/LC_MESSAGES/<domain>.mo
 *
 * <dir> is INTL_DEFAULT_DIR unless bindtextdomain names another (a pack
 * binds its own locale/ folder). <lang> is the user's language (Appearance;
 * intl_language), tried as hu_HU, then hu. Text no catalog has comes back
 * as it was given: English. The catalog's Plural-Forms header says which
 * plural form a number takes, so ngettext works for any language.
 *
 * Built into native programs (lib/) and, for POSIX apps, /lib/libintl.so.
 * Not thread-safe: set the domain and language before starting threads.
 */

#define INTL_DEFAULT_DIR "/usr/share/locale"

#ifndef LC_MESSAGES
#define LC_MESSAGES 5
#endif

/* The translation of msgid in the current domain (textdomain), or msgid. */
char *gettext(const char *msgid);
/* ... in the given domain. */
char *dgettext(const char *domain, const char *msgid);
/* ... category must be LC_MESSAGES (there is no other). */
char *dcgettext(const char *domain, const char *msgid, int category);

/* The form for the number n: the translation's plural form n takes, or
   msgid (n == 1) / msgid_plural (otherwise) when there is none. */
char *ngettext(const char *msgid, const char *msgid_plural, unsigned long n);
char *dngettext(const char *domain, const char *msgid, const char *msgid_plural,
                unsigned long n);
char *dcngettext(const char *domain, const char *msgid, const char *msgid_plural,
                 unsigned long n, int category);

/* The current domain: set it (domain != NULL) and/or return it. The first
   one is "messages". */
char *textdomain(const char *domain);
/* Where domain's catalogs are (dirname != NULL: from now on); returns it. */
char *bindtextdomain(const char *domain, const char *dirname);
/* Catalogs are UTF-8, and so is what comes back: accepted, not changed. */
char *bind_textdomain_codeset(const char *domain, const char *codeset);

/* Text with a context: the same English words with two meanings ("Open" a
   file, "Open" as a state) get two translations. The key is
   context "\004" msgid, as GNU gettext's gettext.h builds it (msgctxt in
   the .po file). The context must be a string literal. */
#define pgettext(ctx, msgid) intl_pgettext(0, ctx "\004" msgid, msgid)
#define dpgettext(domain, ctx, msgid) intl_pgettext(domain, ctx "\004" msgid, msgid)
#define npgettext(ctx, msgid, msgid_plural, n) \
    intl_npgettext(0, ctx "\004" msgid, msgid, msgid_plural, n)
#define dnpgettext(domain, ctx, msgid, msgid_plural, n) \
    intl_npgettext(domain, ctx "\004" msgid, msgid, msgid_plural, n)
const char *intl_pgettext(const char *domain, const char *key, const char *msgid);
const char *intl_npgettext(const char *domain, const char *key, const char *msgid,
                           const char *msgid_plural, unsigned long n);

/* ---- LeptOS ---- */

/* The language catalogs are looked up for: a locale code, "hu_HU". From the
   first of: intl_set_language; the LANGUAGE variable (its first entry);
   the user's choice (Appearance, user_lang: the locale file, then LANG);
   "en_US". */
const char *intl_language(void);
/* Use this language from now on (NULL: back to the user's); catalogs
   already loaded are dropped. */
void intl_set_language(const char *code);

/* ---- LeptOS: numbers, sizes, dates and times in the language's way ----
 *
 * lib/intlfmt.c. The rules come from the language's file in
 * /usr/share/system/lang (<code>.txt: decimal=, thousands=, date=, ...;
 * docs/localization.md), for intl_language(); a language without one
 * (or a line it lacks) gets en_US's. Each writes a 0-terminated string
 * into buf (cut short if it does not fit) and returns buf. */

/* A calendar time; the weekday is worked out from the date. */
struct intl_time {
    int year, month, day;               /* 2026, 1-12, 1-31 */
    int hour, minute, second;           /* 0-23, 0-59, 0-59 */
};

/* 1234567 -> "1,234,567" (en), "1.234.567" (de), "1 234 567" (fr, hu). */
char *intl_number(char *buf, size_t size, long long value);
/* value / 10^decimals with that many decimals: (31415, 2) -> "314.15",
   "314,15". */
char *intl_fixed(char *buf, size_t size, long long value, int decimals);
/* A size in bytes, in binary units: "512 B", "1.5 KiB", "23.4 MiB",
   "512 MiB" (one decimal below 100); French "1,5 Kio". */
char *intl_size(char *buf, size_t size, unsigned long long bytes);

/* strftime's way, with the language's names and patterns:
 *   %Y year  %y year % 100  %m month 01-12  %d day 01-31  %H hour 00-23
 *   %I hour 01-12  %M minute  %S second  %p AM/PM  %B month's name
 *   %b its short name  %A weekday's name  %a its short name  %%
 *   %x the date  %X the time  %R the time without seconds
 *   %L the long date ("Tuesday, December 15, 2026"; LeptOS's own)
 * A '-' after the % drops the leading zero: %-d, %-H (as in glibc). */
char *intl_strftime(char *buf, size_t size, const char *format, const struct intl_time *t);
/* %x, %L, %X and %R by themselves. */
char *intl_date(char *buf, size_t size, const struct intl_time *t);
char *intl_date_long(char *buf, size_t size, const struct intl_time *t);
char *intl_time_str(char *buf, size_t size, const struct intl_time *t, int seconds);

/* The clock's hours, over the language's way and the user's choice (the
   locale file's HOURS): 12, 24, or 0 to go back to those. */
void intl_set_hours(int hours);

/* The day weeks start on: 0 Sunday, 1 Monday. */
int intl_first_weekday(void);
/* The weekday of a date: 0 Sunday ... 6 Saturday. */
int intl_weekday(int year, int month, int day);
/* Seconds since 1970 (UTC) as a calendar time. */
void intl_time_from_unix(unsigned long long seconds, struct intl_time *t);

#ifdef __cplusplus
}
#endif
