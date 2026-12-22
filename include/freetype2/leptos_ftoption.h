/*
 * FreeType's options for LeptOS: the stock list (third_party/freetype/
 * include/freetype/config/ftoption.h, where every option is explained),
 * with the libraries LeptOS has turned on and what needs one it lacks
 * turned off. Chosen with -DFT_CONFIG_OPTIONS_H=<leptos_ftoption.h>,
 * FreeType's own hook for this, so its sources stay as they are.
 *
 * FreeType is /lib/libfreetype.so: the font engine for any app (NetSurf's
 * text among them), with every font format of the stock build but Apple's
 * HVF (leptos_ftmodule.h).
 */
#ifndef LEPTOS_FTOPTION_H
#define LEPTOS_FTOPTION_H

#include <freetype/config/ftoption.h>

/* Compressed fonts (.pcf.gz, WOFF): with LeptOS's zlib (libz.so) rather
   than the copy FreeType carries. .Z (LZW) is FreeType's own code. */
#define FT_CONFIG_OPTION_SYSTEM_ZLIB

/* Colour bitmap glyphs (emoji in PNG, sbix and CBDT tables): with
   libpng.so. */
#define FT_CONFIG_OPTION_USE_PNG

/* Left as the stock list has them: SVG glyphs (FT_CONFIG_OPTION_SVG: the
   ot-svg module hands them to a renderer the app sets, FT_Property_Set
   "svg-hooks"); no bzip2 (.pcf.bz2), Brotli (WOFF2) or HarfBuzz, which
   LeptOS does not have. */

/* Apple's HVF fonts need Apple's HVF library: not built. */
#undef FT_CONFIG_OPTION_HVF

/* Fonts from Macintosh resource forks: not on LeptOS. */
#undef FT_CONFIG_OPTION_MAC_FONTS
#undef FT_CONFIG_OPTION_GUESSING_EMBEDDED_RFORK

/* No environment variables steer FreeType (FREETYPE_PROPERTIES). */
#undef FT_CONFIG_OPTION_ENVIRONMENT_PROPERTIES

#endif
