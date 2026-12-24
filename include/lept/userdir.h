#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The current user's home directory, from /etc/passwd. Native programs have
 * no getpwuid, so this parses the file for the uid sys_getcred reports. It
 * is in libc.so (<lept/userdir.h> in the devkit), so POSIX programs have it
 * too, though getpwuid(getuid()) does the same there.
 * Returns 1 and fills `out` on success, 0 otherwise.
 */
int user_home(char *out, size_t sz);

/*
 * Languages. Each installed language is a file in LANG_DIR named by its
 * locale code -- /usr/share/system/lang/hu_HU.txt -- whose `name=` line is
 * the language's own name ("Magyar"); later it can hold translated text too.
 * The user's choice (Appearance) is kept in <LOCALAPPDATA>/locale as
 *
 *     LANG=hu_HU.UTF-8
 *
 * and the greeter sets the session's LANG from it at login. LANG can be
 * older than the file (and a program may have no environment), so
 * programs ask user_lang().
 */
#define LANG_DIR      "/usr/share/system/lang"
#define LANG_CODE_MAX 24                /* "hu_HU" */
#define LANG_NAME_MAX 48                /* "Magyar" */
#define LANG_DEFAULT  "en_US"

/* A locale code is letters, digits and '_' ("en_US", "hu_HU"), at most
   LANG_CODE_MAX - 1 long. */
int lang_code_ok(const char *code);

/* The code of a LANG value: "hu_HU.UTF-8" and "hu_HU@euro" give "hu_HU".
   Returns 1, or 0 if it is not a language (empty, "C", "POSIX"). */
int lang_code_of(const char *lang, char *out, size_t sz);

/* Call fn for each installed language, in no order, with its code and its
   own name (the code if the file has no name= line). Returns how many, or a
   negative RAT_E* if LANG_DIR cannot be read. */
int lang_list(void (*fn)(const char *code, const char *name, void *arg), void *arg);

/* The user's language code: the locale file in `appdata` (LOCALAPPDATA;
   NULL or "" means ~/.config), else `lang_env` (the LANG variable, may be
   NULL), else LANG_DEFAULT. The file comes first: it is the newest choice,
   while LANG was set at login. Always fills `out`; returns 1 if the user
   chose, 0 for the default. Pass the variables in: native programs read
   them with rat_getenv, POSIX ones with getenv. */
int user_lang(const char *appdata, const char *lang_env, char *out, size_t sz);

/* Keep `code` as the user's language: write <appdata>/locale. 0, or a
   negative RAT_E*. */
int user_lang_save(const char *appdata, const char *code);

/* Any line of the locale file, KEY=value: LANG, and HOURS (12 or 24: the
   clock's hours; unset, the language's way). user_locale_get returns 1 and
   fills `out` if the file has the key; user_locale_set keeps the other
   lines, and an empty or NULL value removes the key (0, or a RAT_E*). */
#define USER_LOCALE_MAX 512
int user_locale_get(const char *appdata, const char *key, char *out, size_t sz);
int user_locale_set(const char *appdata, const char *key, const char *value);

#ifdef __cplusplus
}
#endif
