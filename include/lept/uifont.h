#pragma once

#include "gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Apply the user's chosen appearance font to a window, so an app or dialog
 * draws in the same font as the rest of the desktop. It reads the font path
 * from ~/.config/appearance, loads it into *storage, and makes it the window
 * font. Returns 1 if a font was applied, 0 if none was (the window keeps the
 * built-in font) -- callers need not care which, as long as they size text
 * with gfx_font_scale()/gfx_text_width() rather than assuming a fixed cell.
 *
 * It finds the home directory with user_home() (libc.so has it too), so
 * native programs and POSIX ones (through libgfx.so) can both use it.
 */
int gfx_default_font(struct gfx_window *w, struct gfx_font *storage);

#ifdef __cplusplus
}
#endif
