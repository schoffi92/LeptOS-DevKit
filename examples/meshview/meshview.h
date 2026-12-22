/*
 * meshview.h - the Lua modules the host program gives its script:
 *
 *   win   the window, its events, 2D drawing over the 3D picture, dialogs
 *   gl    OpenGL 1.1 and GLU, the calls a viewer needs (lgl.c)
 *   mesh  MD2, OBJ and FBX meshes: loading and drawing (lmesh.c)
 */
#ifndef MESHVIEW_H
#define MESHVIEW_H

#include "lua.h"

int luaopen_win(lua_State *L);
int luaopen_gl(lua_State *L);
int luaopen_mesh(lua_State *L);

/* Changes each time win opens or closes its GL context (lwin.c): a mesh
   whose textures were made under another number has lost them, as GL
   names belong to the context that made them (lmesh.c). */
extern unsigned meshview_gl_generation;

#endif
