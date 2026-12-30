/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * system.h - which system this is built for, as tools/system.sh says it, and
 * where a .saclfx file has the library for it.
 */
#ifndef SACL_SYSTEM_H
#define SACL_SYSTEM_H

#if defined __LeptOS__
#define SACL_OS "leptos"
#elif defined __linux__
#define SACL_OS "linux"
#elif defined __FreeBSD__
#define SACL_OS "freebsd"
#else
#error "a system SACL does not know yet"
#endif

#if defined __x86_64__
#define SACL_CPU "x86_64"
#elif defined __aarch64__
#define SACL_CPU "aarch64"
#else
#error "a processor SACL does not know yet"
#endif

#define SACL_SYSTEM  SACL_OS "-" SACL_CPU
#define SACL_LIBRARY "lib/" SACL_SYSTEM ".so"

#endif
