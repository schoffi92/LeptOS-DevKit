/*
 * meshview.h - the Lua modules the host program gives its script, and its
 * GL widget:
 *
 *   mgf   LeptOS's widgets: the subset of /bin/lua's mgf module the viewer
 *         uses (lmgf.c), plus parent:glview()
 *   gl    OpenGL 1.1 and GLU, the calls a viewer needs (lgl.c)
 *   mesh  MD2, OBJ and FBX meshes: loading and drawing (lmesh.c)
 */
#ifndef MESHVIEW_H
#define MESHVIEW_H

#include <stdint.h>
#include <mgf.h>
#include "lua.h"

int luaopen_mgf(lua_State *L);
int luaopen_gl(lua_State *L);
int luaopen_mesh(lua_State *L);

/* glview.c: an MGF widget drawn with OpenGL 1.1, in a GL context of its
   own, made current when the widget is made (and kept current). draw is
   called with the context current when the picture is needed again;
   input gets the widget's events (mgf.h's MgfEvent): 1 if it used one. */
typedef void (*GlviewDrawFn)(MgfWidget *w, int width, int height, void *data);
typedef int  (*GlviewInputFn)(MgfWidget *w, const MgfEvent *ev, void *data);
MgfWidget *glview_new(MgfWidget *parent);           /* NULL: no memory */
int  glview_is(const MgfWidget *w);
void glview_set_draw(MgfWidget *w, GlviewDrawFn fn, void *data);
void glview_set_input(MgfWidget *w, GlviewInputFn fn, void *data);
void glview_redraw(MgfWidget *w);                   /* draw again, then paint */
/* Text over the picture (16 at most), until glview_clear_labels. */
int  glview_add_label(MgfWidget *w, int x, int y, const char *text, uint32_t color);
void glview_clear_labels(MgfWidget *w);
int  glview_save_png(MgfWidget *w, const char *path);   /* 0, or image.h's error */

/* Changes each time a GL context is made or destroyed (glview.c): a mesh
   whose textures were made under another number has lost them, as GL
   names belong to the context that made them (lmesh.c). */
extern unsigned meshview_gl_generation;

#endif
