/*
 * SDL_config.h - SDL2's build configuration for LeptOS (docs/sdl2.md), in
 * place of the one CMake or configure would write. mk/sdl2.mk puts it
 * beside SDL's own headers in the staged include folder (SDL2/), over
 * SDL's generic SDL_config.h, so SDL and every program using it agree.
 *
 * SDL is compiled as a plain Unix (no __linux__: mk/sdl2.mk takes the
 * compiler's Linux macros away). What LeptOS has:
 *   video   our driver (lib/sdl2/SDL_leptosvideo.c): gfx windows, the
 *           software renderer; no OpenGL, no Vulkan
 *   audio   our driver (lib/sdl2/SDL_leptosaudio.c): an audiod stream
 *   threads pthreads (docs/threads.md); timers through clock_gettime
 *   loadso  dlopen; filesystem: ours (lib/sdl2/SDL_leptosfilesystem.c)
 *   joystick  ours (lib/sdl2/SDL_leptosjoystick.c): inputd's pads, and
 *           game controllers for those in the standard layout; rumble
 * No haptics (SDL_JoystickRumble needs none), sensors, HIDAPI or power
 * information.
 *
 * Our drivers fill SDL's "dummy" places (SDL_VIDEO_DRIVER_DUMMY,
 * SDL_AUDIO_DRIVER_DUMMY, SDL_JOYSTICK_DUMMY): SDL's lists of drivers are
 * fixed in its sources, and those are the ones every platform may have.
 * The video and audio ones are named "leptos"; SDL's own dummy drivers
 * are not built.
 */
#ifndef SDL_config_h_
#define SDL_config_h_

#include "SDL_platform.h"

#define SIZEOF_VOIDP 8
#define HAVE_GCC_ATOMICS 1

/* The C library: newlib and the POSIX layer. */
#define HAVE_LIBC 1
#define STDC_HEADERS 1
#define HAVE_CTYPE_H 1
#define HAVE_FLOAT_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_LIMITS_H 1
#define HAVE_MALLOC_H 1
#define HAVE_MATH_H 1
#define HAVE_MEMORY_H 1
#define HAVE_SIGNAL_H 1
#define HAVE_STDARG_H 1
#define HAVE_STDDEF_H 1
#define HAVE_STDINT_H 1
#define HAVE_STDIO_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRINGS_H 1
#define HAVE_STRING_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_WCHAR_H 1
#define HAVE_DLOPEN 1
#define HAVE_MALLOC 1
#define HAVE_CALLOC 1
#define HAVE_REALLOC 1
#define HAVE_FREE 1
#define HAVE_GETENV 1
#define HAVE_SETENV 1
#define HAVE_PUTENV 1
#define HAVE_UNSETENV 1
#define HAVE_QSORT 1
#define HAVE_BSEARCH 1
#define HAVE_ABS 1
#define HAVE_BCOPY 1
#define HAVE_MEMSET 1
#define HAVE_MEMCPY 1
#define HAVE_MEMMOVE 1
#define HAVE_MEMCMP 1
#define HAVE_WCSLEN 1
#define HAVE_WCSDUP 1
#define HAVE_WCSSTR 1
#define HAVE_WCSCMP 1
#define HAVE_WCSNCMP 1
#define HAVE_STRLEN 1
#define HAVE_STRLCPY 1
#define HAVE_STRLCAT 1
#define HAVE_INDEX 1
#define HAVE_RINDEX 1
#define HAVE_STRCHR 1
#define HAVE_STRRCHR 1
#define HAVE_STRSTR 1
#define HAVE_STRTOK_R 1
#define HAVE_STRTOL 1
#define HAVE_STRTOUL 1
#define HAVE_STRTOLL 1
#define HAVE_STRTOULL 1
#define HAVE_STRTOD 1
#define HAVE_ATOI 1
#define HAVE_ATOF 1
#define HAVE_STRCMP 1
#define HAVE_STRNCMP 1
#define HAVE_STRCASECMP 1
#define HAVE_STRNCASECMP 1
#define HAVE_STRCASESTR 1
#define HAVE_SSCANF 1
#define HAVE_VSSCANF 1
#define HAVE_VSNPRINTF 1
#define HAVE_M_PI 1
#define HAVE_ACOS 1
#define HAVE_ACOSF 1
#define HAVE_ASIN 1
#define HAVE_ASINF 1
#define HAVE_ATAN 1
#define HAVE_ATANF 1
#define HAVE_ATAN2 1
#define HAVE_ATAN2F 1
#define HAVE_CEIL 1
#define HAVE_CEILF 1
#define HAVE_COPYSIGN 1
#define HAVE_COPYSIGNF 1
#define HAVE_COS 1
#define HAVE_COSF 1
#define HAVE_EXP 1
#define HAVE_EXPF 1
#define HAVE_FABS 1
#define HAVE_FABSF 1
#define HAVE_FLOOR 1
#define HAVE_FLOORF 1
#define HAVE_FMOD 1
#define HAVE_FMODF 1
#define HAVE_LOG 1
#define HAVE_LOGF 1
#define HAVE_LOG10 1
#define HAVE_LOG10F 1
#define HAVE_LROUND 1
#define HAVE_LROUNDF 1
#define HAVE_POW 1
#define HAVE_POWF 1
#define HAVE_ROUND 1
#define HAVE_ROUNDF 1
#define HAVE_SCALBN 1
#define HAVE_SCALBNF 1
#define HAVE_SIN 1
#define HAVE_SINF 1
#define HAVE_SQRT 1
#define HAVE_SQRTF 1
#define HAVE_TAN 1
#define HAVE_TANF 1
#define HAVE_TRUNC 1
#define HAVE_TRUNCF 1
#define HAVE_FSEEKO 1
#define HAVE_SETJMP 1
#define HAVE_NANOSLEEP 1
#define HAVE_CLOCK_GETTIME 1
#define HAVE_MPROTECT 1
#define HAVE_PTHREAD_SETNAME_NP 1
#define HAVE_SEM_TIMEDWAIT 1
#define HAVE_POLL 1
#define HAVE__EXIT 1
/* TinyCC (/bin/tcc on LeptOS) has no SSE intrinsics: SDL_cpuinfo.h then
   leaves out all their headers. */
#ifdef __TINYC__
#define SDL_DISABLE_IMMINTRIN_H 1
#define SDL_DISABLE_MMINTRIN_H 1
#define SDL_DISABLE_XMMINTRIN_H 1
#define SDL_DISABLE_EMMINTRIN_H 1
#define SDL_DISABLE_PMMINTRIN_H 1
#else
#define HAVE_IMMINTRIN_H 1
#endif

/* The parts of SDL left out. */
#define SDL_HAPTIC_DISABLED 1
#define SDL_HIDAPI_DISABLED 1
#define SDL_SENSOR_DISABLED 1
#define SDL_POWER_DISABLED 1

/* The drivers. */
#define SDL_VIDEO_DRIVER_DUMMY 1        /* ours, named "leptos" (see above) */
#define SDL_AUDIO_DRIVER_DUMMY 1        /* ours, named "leptos" */
#define SDL_VIDEO_RENDER_SW 1           /* (always there in SDL2: the software renderer) */
#define SDL_VIDEO_OPENGL 1              /* SDL_GL_*: our libGL.so.1, GL 1.1 (no GL renderer) */
#define SDL_THREAD_PTHREAD 1
#define SDL_THREAD_PTHREAD_RECURSIVE_MUTEX 1
#define SDL_TIMER_UNIX 1
#define SDL_LOADSO_DLOPEN 1
#define SDL_LOCALE_UNIX 1               /* the language from LANG, which login sets */
#define SDL_MISC_DUMMY 1                /* SDL_OpenURL: not supported */
#define SDL_HAPTIC_DUMMY 1
#define SDL_SENSOR_DUMMY 1
#define SDL_JOYSTICK_DUMMY 1             /* ours: inputd's pads (see above) */

/* SDL's dynamic API stays on (SDL insists): setting SDL_DYNAMIC_API=path
   in the environment makes a program use the SDL at path instead, through
   dlopen. Without it, nothing changes. */

#endif /* SDL_config_h_ */
