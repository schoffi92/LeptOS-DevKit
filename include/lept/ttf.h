#pragma once

/*
 * ttf - rasterize a TrueType font into a grayscale gfx_font.
 *
 * Wraps stb_truetype (third_party/stb). It needs floating point and a heap, so
 * it is built only into POSIX apps (newlib). A program without those (the
 * native terminal) cannot call it; instead ttf_bake writes the result as an
 * RFN2 file that gfx_load_font can read anywhere.
 */

#include "gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Rasterize ASCII 32..126 of the TrueType file `path` at `px` pixel height
   into the grayscale font `f`. If `mono_w` > 0 every glyph is centred in a
   cell of that width and advanced by it (monospace). Returns 0, or -1. */
int ttf_load(const char *path, int px, int mono_w, struct gfx_font *f);

/* The same, but write the result to `outpath` as an RFN2 font file. */
int ttf_bake(const char *path, int px, int mono_w, const char *outpath);

#ifdef __cplusplus
}
#endif
