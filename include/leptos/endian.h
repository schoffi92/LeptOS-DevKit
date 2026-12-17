#pragma once

/*
 * <endian.h>, as glibc spells it, on top of newlib's <machine/endian.h>.
 *
 * Portable code checks __linux__ and then includes <endian.h>; our build
 * compiler targets Linux, so such code (dr_flac) comes here. newlib calls
 * the macros _BYTE_ORDER / _LITTLE_ENDIAN; glibc adds the __ names.
 */

#include <machine/endian.h>

#ifndef __LITTLE_ENDIAN
#define __LITTLE_ENDIAN _LITTLE_ENDIAN
#endif
#ifndef __BIG_ENDIAN
#define __BIG_ENDIAN    _BIG_ENDIAN
#endif
#ifndef __BYTE_ORDER
#define __BYTE_ORDER    _BYTE_ORDER
#endif
