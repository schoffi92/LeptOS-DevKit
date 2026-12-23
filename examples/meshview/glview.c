/*
 * glview.c - an MGF widget of meshview's own (devkit docs/mgf.md, "A widget
 * of your own"): a view drawn with OpenGL 1.1.
 *
 * The widget owns a GL context (<GL/lept.h>) whose buffers are the
 * widget's size, made again when the layout gives it a new one. To paint,
 * it calls its draw function with the context current (only when it was
 * asked to draw again, glview_redraw, or its size changed), keeps the
 * picture, and copies it into the window through libgfx
 * (mgf_paint_gfx_begin), the part being painted only: a menu closing over
 * it costs a copy, not a draw. Its input (the mouse, the wheel, keys) goes
 * to its input function. It takes the keyboard focus when clicked.
 *
 * Its context is made current when the widget is made and stays current,
 * so GL calls (and textures, made when a mesh is loaded) work from then on.
 * One glview a program: GL's textures belong to the context that made them.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <gfx.h>
#include <image.h>
#include <mgf.h>
#include <GL/gl.h>
#include <GL/lept.h>
#include "meshview.h"

unsigned meshview_gl_generation;

#define MAX_LABELS 16

struct glview {
    LGLcontext *ctx;
    int cw, ch;                         /* the context's buffers */
    uint32_t *pix;                      /* the last picture, cw x ch XRGB */
    int dirty;                          /* draw again before painting */
    GlviewDrawFn draw;
    void *draw_data;
    GlviewInputFn input;
    void *input_data;
    int nlabels;
    struct { int x, y; uint32_t color; char text[48]; } labels[MAX_LABELS];
};

static void gv_destroy(MgfWidget *w)
{
    struct glview *g = mgf_priv(w);
    if (g->ctx) {
        if (lglGetCurrentContext() == g->ctx)
            lglMakeCurrent(NULL);
        lglDestroyContext(g->ctx);
        g->ctx = NULL;
        meshview_gl_generation++;       /* the textures made in it are gone */
    }
    free(g->pix);
    g->pix = NULL;
}

/* Buffers of width x height. 0, or -1 without memory. */
static int gv_size(struct glview *g, int width, int height)
{
    if (width < 1)
        width = 1;
    if (height < 1)
        height = 1;
    if (!g->ctx)
        return -1;
    if (width != g->cw || height != g->ch || !g->pix) {
        if ((width != g->cw || height != g->ch) && lglResizeBuffers(g->ctx, width, height) < 0)
            return -1;
        uint32_t *np = realloc(g->pix, (size_t)width * height * 4);
        if (!np)
            return -1;
        g->pix = np;
        g->cw = width;
        g->ch = height;
        g->dirty = 1;
    }
    return 0;
}

static void gv_paint(MgfWidget *w, MgfPainter *p)
{
    struct glview *g = mgf_priv(w);
    int W = mgf_paint_width(p), H = mgf_paint_height(p);
    if (W < 1 || H < 1)
        return;
    if (gv_size(g, W, H) < 0) {
        mgf_paint_fill(p, 0, 0, W, H, 0x000000);
        mgf_paint_text(p, 8, 8, "No memory for the GL view", 0xFFFFFF);
        return;
    }
    if (g->dirty) {
        g->dirty = 0;                   /* first: a draw may ask for another */
        lglMakeCurrent(g->ctx);
        if (g->draw) {
            g->draw(w, W, H, g->draw_data);
        } else {
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        }
        glFinish();
        lglCopyToXRGB(g->ctx, g->pix, W, W, H);
    }
    /* the picture into the part being painted: widget (x, y) is (x + dx,
       y + dy) there, and the part may be smaller than the widget */
    struct gfx_window scratch;
    int dx = 0, dy = 0;
    struct gfx_window *gw = mgf_paint_gfx_begin(p, &scratch, &dx, &dy);
    if (gw) {
        int x0 = dx < 0 ? -dx : 0, y0 = dy < 0 ? -dy : 0;
        int x1 = W + dx > gw->width ? gw->width - dx : W;
        int y1 = H + dy > gw->height ? gw->height - dy : H;
        for (int y = y0; x1 > x0 && y < y1; y++)
            memcpy(gw->pixels + (size_t)(y + dy) * gw->width + x0 + dx,
                   g->pix + (size_t)y * W + x0, (size_t)(x1 - x0) * 4);
        mgf_paint_gfx_end(p);
    }
    for (int i = 0; i < g->nlabels; i++)
        mgf_paint_text(p, g->labels[i].x, g->labels[i].y, g->labels[i].text, g->labels[i].color);
}

static int gv_event(MgfWidget *w, const MgfEvent *ev)
{
    struct glview *g = mgf_priv(w);
    if (ev->type == MGF_EV_PRESS)
        mgf_set_focus(w);
    return g->input ? g->input(w, ev, g->input_data) : 0;
}

static void gv_hint(MgfWidget *w, int *width, int *height)
{
    (void)w;
    *width = 320;
    *height = 240;
}

static const MgfClass glview_class = { "glview", sizeof(struct glview), NULL, gv_destroy,
                                       gv_paint, gv_event, gv_hint, NULL, NULL };

MgfWidget *glview_new(MgfWidget *parent)
{
    LGLcontext *ctx = lglCreateContext(64, 64, LGL_DEPTH);
    if (!ctx)
        return NULL;
    MgfWidget *w = mgf_widget_new(parent, &glview_class);
    if (!w) {
        lglDestroyContext(ctx);
        return NULL;
    }
    struct glview *g = mgf_priv(w);
    g->ctx = ctx;
    g->cw = g->ch = 64;
    g->dirty = 1;
    lglMakeCurrent(ctx);
    meshview_gl_generation++;
    mgf_set_flags(w, MGF_FOCUSABLE, 1);
    return w;
}

int glview_is(const MgfWidget *w)
{
    return w && mgf_class(w) == &glview_class;
}

void glview_set_draw(MgfWidget *w, GlviewDrawFn fn, void *data)
{
    struct glview *g = mgf_priv(w);
    g->draw = fn;
    g->draw_data = data;
    glview_redraw(w);
}

void glview_set_input(MgfWidget *w, GlviewInputFn fn, void *data)
{
    struct glview *g = mgf_priv(w);
    g->input = fn;
    g->input_data = data;
}

void glview_redraw(MgfWidget *w)
{
    struct glview *g = mgf_priv(w);
    g->dirty = 1;
    mgf_update(w);
}

void glview_clear_labels(MgfWidget *w)
{
    struct glview *g = mgf_priv(w);
    if (g->nlabels)
        mgf_update(w);
    g->nlabels = 0;
}

int glview_add_label(MgfWidget *w, int x, int y, const char *text, uint32_t color)
{
    struct glview *g = mgf_priv(w);
    if (g->nlabels == MAX_LABELS)
        return -1;
    g->labels[g->nlabels].x = x;
    g->labels[g->nlabels].y = y;
    g->labels[g->nlabels].color = color;
    snprintf(g->labels[g->nlabels].text, sizeof g->labels[0].text, "%s", text);
    g->nlabels++;
    mgf_update(w);
    return 0;
}

int glview_save_png(MgfWidget *w, const char *path)
{
    struct glview *g = mgf_priv(w);
    if (!g->pix)
        return IMAGE_ENOMEM;
    size_t n = (size_t)g->cw * g->ch;
    uint8_t *rgba = malloc(n * 4);
    if (!rgba)
        return IMAGE_ENOMEM;
    for (size_t i = 0; i < n; i++) {
        uint32_t px = g->pix[i];
        rgba[i * 4] = px >> 16;
        rgba[i * 4 + 1] = px >> 8;
        rgba[i * 4 + 2] = px;
        rgba[i * 4 + 3] = 255;
    }
    int rc = image_save_png(path, g->cw, g->ch, rgba, 0);
    free(rgba);
    return rc;
}
