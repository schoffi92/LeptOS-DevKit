#pragma once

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
