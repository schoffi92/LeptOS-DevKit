/*
 * libogg's config_types.h for LeptOS: what its configure script writes from
 * third_party/libogg/include/ogg/config_types.h.in on x86-64 (stdint.h has
 * the exact-width types). <ogg/os_types.h> includes it as
 * <ogg/config_types.h>: src/user/mk/ogg.mk puts lib/ogg on the include path,
 * for libogg itself and for every program that uses it.
 */
#ifndef __CONFIG_TYPES_H__
#define __CONFIG_TYPES_H__

#include <stdint.h>

typedef int16_t  ogg_int16_t;
typedef uint16_t ogg_uint16_t;
typedef int32_t  ogg_int32_t;
typedef uint32_t ogg_uint32_t;
typedef int64_t  ogg_int64_t;
typedef uint64_t ogg_uint64_t;

#endif
