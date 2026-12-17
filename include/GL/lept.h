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

/* The address of a GL function by its name ("glDrawArrays"), or NULL. */
void (*lglGetProcAddress(const char *name))(void);

#ifdef __cplusplus
}
#endif

#endif
