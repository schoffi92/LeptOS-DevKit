/*
 * <GL/lept.h> - OpenGL contexts on LeptOS (libGL.so), the part GLX, WGL
 * or EGL play elsewhere.
 *
 * A context owns its own framebuffer in memory: a colour buffer (RGBA,
 * 8 bits each), and a depth buffer and a stencil buffer if asked for. GL
 * draws there; lglSwapWindow copies the picture into a gfx window (the
 * window is the front buffer, the context's buffer the back buffer).
 *
 *     struct gfx_window w;
 *     gfx_open(&w, 640, 480, "Spin");
 *     LGLcontext *ctx = lglCreateContext(w.width, w.height, LGL_DEPTH);
 *     lglMakeCurrent(ctx);
 *     ... glClear, glBegin, ... ...
 *     lglSwapWindow(ctx, &w);
 *
 * Each thread has its own current context. A context's GL calls must come
 * from the thread it is current in.
 */
#ifndef GL_LEPT_H
#define GL_LEPT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct lgl_context LGLcontext;
struct gfx_window;

#define LGL_DEPTH   1       /* a depth buffer (glDepthFunc, GL_DEPTH_TEST) */
#define LGL_STENCIL 2       /* an 8-bit stencil buffer */

/* A context whose buffers are width x height pixels; flags are LGL_*.
   NULL if there is no memory for it. */
LGLcontext *lglCreateContext(int width, int height, int flags);
void lglDestroyContext(LGLcontext *ctx);

/* The calling thread's current context (NULL: none). The first time a
   context is made current its viewport and scissor box become its whole
   buffer, as with GLX. 0, or -1 if ctx is NULL and nothing was current. */
int lglMakeCurrent(LGLcontext *ctx);
LGLcontext *lglGetCurrentContext(void);

/* New buffer sizes (a window was resized). The contents become undefined;
   the viewport stays as it was: a program sets it with glViewport. 0, or
   -1 without memory (the old buffers are kept). */
int lglResizeBuffers(LGLcontext *ctx, int width, int height);
void lglGetBufferSize(LGLcontext *ctx, int *width, int *height);

/* The picture, top row first, as XRGB pixels (0x00RRGGBB) into dst,
   stride pixels apart, at most width x height of it. */
void lglCopyToXRGB(LGLcontext *ctx, uint32_t *dst, int stride, int width, int height);

/* Copy the picture into window w (the part both cover) and show it. */
void lglSwapWindow(LGLcontext *ctx, struct gfx_window *w);

/* Post-processing: effects on the picture as lglCopyToXRGB and
   lglSwapWindow copy it out (GL's own buffers, and so glReadPixels, are
   untouched). spec is "name[:value],...": saturation (0..4), contrast
   (0..4), brightness (-1..1), gamma (0.2..5), vignette (0..1),
   scanlines (0..1), dither (2..64 levels); they run in that order,
   whatever the order written. NULL or "" turns it off. 0, or -1 for a
   spec it does not take (then the chain in force stays). */
int lglSetPost(LGLcontext *ctx, const char *spec);
/* The chain in force, as set; "" for none. */
const char *lglGetPost(LGLcontext *ctx);

/* The depth effects, fog and dof, need a depth buffer (LGL_DEPTH; without
   one lglSetPost refuses them). They work on distance, 0 at the near plane
   and 1 at the far one, from the depth buffer and: near and far as given
   here; or, if not given, the projection in force when the picture is
   copied out, when it is a perspective one (glFrustum, gluPerspective);
   or else the depth values as they are (glOrtho). A program that ends its
   frame with an orthographic projection (text, a HUD) gives its scene's
   near and far here. far <= near forgets them. */
void lglSetPostDepth(LGLcontext *ctx, float near_plane, float far_plane);

/* The program's own effect: fn(pixels, depth, width, height, user) gets
   the whole picture once the built-in effects that look at neighbours
   have run, before those done pixel by pixel (colour, vignette,
   scanlines, dither): pixels 0x00RRGGBB, top row first, to change in
   place; depth the distance 0..1 for each pixel, or NULL without a depth
   buffer. It runs in the thread that copies the picture out (the one
   calling lglSwapWindow). NULL removes it. */
typedef void (*LGLpostfn)(uint32_t *pixels, const float *depth, int width, int height,
                          void *user);
void lglSetPostCallback(LGLcontext *ctx, LGLpostfn fn, void *user);

/* The effects a chain may name, in the order they run: for programs that
   list them or build chains (glinfo, the Games app's settings). `value`
   is 0 for an effect that takes none (fxaa); else name:v takes min..max
   (`whole`: a whole number), def when left out. `more` describes a second
   value after another ':' (or is NULL). */
typedef struct {
    const char *name;
    int value, whole, needs_depth;
    float min, max, def;
    const char *more;
    const char *what;
} LGLposteffect;
const LGLposteffect *lglPostEffects(int *count);

/* Ready-made chains with a name each, the first "off" (""): gears' P key
   and the Games app's settings. A chain with dof assumes the scene sits
   around distance 0.6 (gears' gears between planes 5 and 60). */
typedef struct {
    const char *name;
    const char *chain;
} LGLpostpreset;
const LGLpostpreset *lglPostPresets(int *count);

/* How many threads draw triangles (docs/opengl.md, "Threads"): from
   LEPTOS_GL_THREADS, else the processors running, at most 8; 1 draws on
   the calling thread alone. lglSetThreads(n) changes it for every context
   (0: as at the start) and returns what it is now. The picture is the
   same either way. */
int lglGetThreads(void);
int lglSetThreads(int n);

/* The address of a GL function by its name ("glDrawArrays"), or NULL. */
void (*lglGetProcAddress(const char *name))(void);

#ifdef __cplusplus
}
#endif

#endif
