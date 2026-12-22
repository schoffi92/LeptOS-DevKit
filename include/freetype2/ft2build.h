/*
 * ft2build.h - the devkit's (mk/drive.mk puts it in usr/include/freetype2):
 * an application that includes FreeType sees the configuration
 * libfreetype.so was built with, LeptOS's options and modules
 * (leptos_ftoption.h, leptos_ftmodule.h; src/user/mk/freetype.mk), as
 * FreeType's docs/CUSTOMIZE says to do for a custom build. FreeType's own
 * ft2build.h is the include line at the end.
 */
#ifndef FT2BUILD_H_
#define FT2BUILD_H_

#ifndef FT_CONFIG_OPTIONS_H
#define FT_CONFIG_OPTIONS_H <leptos_ftoption.h>
#endif
#ifndef FT_CONFIG_MODULES_H
#define FT_CONFIG_MODULES_H <leptos_ftmodule.h>
#endif

#include <freetype/config/ftheader.h>

#endif /* FT2BUILD_H_ */
