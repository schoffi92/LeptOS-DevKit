/*
 * jconfig.h for IJG libjpeg 9f on LeptOS -- what jconfig.txt asks a port
 * to fill in (third_party/libjpeg/jconfig.txt explains each line). An
 * ANSI C compiler on x86-64: everything there, nothing to work around.
 * Only the library is built, not cjpeg/djpeg, so their file-format
 * switches are left out.
 */
#ifndef LEPTOS_JCONFIG_H
#define LEPTOS_JCONFIG_H

#define HAVE_PROTOTYPES
#define HAVE_UNSIGNED_CHAR
#define HAVE_UNSIGNED_SHORT
#undef CHAR_IS_UNSIGNED             /* char is signed on x86-64 */
#define HAVE_STDDEF_H
#define HAVE_STDLIB_H
#undef NEED_BSD_STRINGS
#undef NEED_SYS_TYPES_H
#undef NEED_FAR_POINTERS
#undef NEED_SHORT_EXTERNAL_NAMES
#undef INCOMPLETE_TYPES_BROKEN
/* boolean: jmorecfg.h's own (an enum, or int where TRUE/FALSE are already
   macros: the same size either way, so the library and its users agree). */

#ifdef JPEG_INTERNALS
#undef RIGHT_SHIFT_IS_UNSIGNED      /* >> on signed values is arithmetic */
#endif

#endif
