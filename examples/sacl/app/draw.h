/* SPDX-License-Identifier: GPL-2.0-only
 * draw.h - smooth round shapes into a window's pixels. */
#ifndef SACL_DRAW_H
#define SACL_DRAW_H

#include <gfx.h>

struct canvas { struct gfx_window *w; int dx, dy; };    /* dx, dy: added to all below */

void draw_dot(const struct canvas *, float x, float y, float r, uint32_t color);
void draw_box(const struct canvas *, float x, float y, float w, float h, float r, uint32_t color);
/* The same, but what is under it shows through: `much` of the colour, 0 to 1. */
void draw_veil(const struct canvas *, float x, float y, float w, float h, float r, uint32_t color, float much);
void draw_line(const struct canvas *, float x0, float y0, float x1, float y1, float width, uint32_t color);

#endif
