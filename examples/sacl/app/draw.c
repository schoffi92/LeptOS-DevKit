/* SPDX-License-Identifier: GPL-2.0-only
 * draw.c - see draw.h. A pixel gets as much of the colour as its middle is
 * inside the shape, by its distance to the edge. */
#include <math.h>
#include "draw.h"

static void put(uint32_t *d, uint32_t color, float part)
{
    if (part <= 0) return;
    const uint32_t a = part >= 1 ? 256 : (uint32_t)(part * 256), b = 256 - a;
    *d = (((*d & 0xff00ff) * b + (color & 0xff00ff) * a) >> 8 & 0xff00ff) | (((*d & 0xff00) * b + (color & 0xff00) * a) >> 8 & 0xff00);
}

struct area { int x0, y0, x1, y1; };

/* What of it is in the window, in the window's pixels. */
static int area(const struct canvas *c, float x0, float y0, float x1, float y1, struct area *a)
{
    a->x0 = (int)floorf(x0) + c->dx;
    a->y0 = (int)floorf(y0) + c->dy;
    a->x1 = (int)ceilf(x1) + c->dx;
    a->y1 = (int)ceilf(y1) + c->dy;
    if (a->x0 < 0) a->x0 = 0;
    if (a->y0 < 0) a->y0 = 0;
    if (a->x1 > c->w->width) a->x1 = c->w->width;
    if (a->y1 > c->w->height) a->y1 = c->w->height;
    return a->x0 < a->x1 && a->y0 < a->y1;
}

void draw_veil(const struct canvas *c, float x, float y, float w, float h, float r, uint32_t color, float much)
{
    struct area a;
    if (!area(c, x, y, x + w, y + h, &a)) return;
    const float mx = x + w / 2 + (float)c->dx, my = y + h / 2 + (float)c->dy;
    for (int v = a.y0; v < a.y1; v++) {
        uint32_t *row = c->w->pixels + (size_t)v * (size_t)c->w->width;
        const float qy = fabsf((float)v + 0.5f - my) - h / 2 + r;
        for (int u = a.x0; u < a.x1; u++) {
            const float qx = fabsf((float)u + 0.5f - mx) - w / 2 + r;
            const float d = (qx > 0 && qy > 0 ? sqrtf(qx * qx + qy * qy) : qx > qy ? qx : qy) - r;
            put(&row[u], color, much * (d < -0.5f ? 1 : 0.5f - d));
        }
    }
}

void draw_box(const struct canvas *c, float x, float y, float w, float h, float r, uint32_t color) { draw_veil(c, x, y, w, h, r, color, 1); }

void draw_dot(const struct canvas *c, float x, float y, float r, uint32_t color) { draw_box(c, x - r, y - r, 2 * r, 2 * r, r, color); }

void draw_line(const struct canvas *c, float x0, float y0, float x1, float y1, float width, uint32_t color)
{
    struct area a;
    const float r = width / 2, dx = x1 - x0, dy = y1 - y0, l = dx * dx + dy * dy;
    if (!area(c, fminf(x0, x1) - r - 1, fminf(y0, y1) - r - 1, fmaxf(x0, x1) + r + 1, fmaxf(y0, y1) + r + 1, &a)) return;
    for (int v = a.y0; v < a.y1; v++) {
        uint32_t *row = c->w->pixels + (size_t)v * (size_t)c->w->width;
        for (int u = a.x0; u < a.x1; u++) {
            const float px = (float)(u - c->dx) + 0.5f - x0, py = (float)(v - c->dy) + 0.5f - y0;
            float t = l > 0 ? (px * dx + py * dy) / l : 0;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            const float ex = px - t * dx, ey = py - t * dy;
            put(&row[u], color, 0.5f + r - sqrtf(ex * ex + ey * ey));
        }
    }
}
