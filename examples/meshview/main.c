/*
 * meshview - a viewer for MD2, OBJ and FBX meshes, drawn with LeptOS's
 * OpenGL 1.1, in a window of MGF widgets. The program is a small Lua host:
 * C loads the meshes and draws them (lmesh.c), and gives Lua GL (lgl.c)
 * and MGF (lmgf.c, with a GL view of its own, glview.c); the viewer
 * itself, its window and its keys, is the Lua script.
 *
 *   meshview <script.lua> [model files...]
 *
 * LeptOS's /bin/lua cannot load modules written in C, so the modules are
 * built into this program, with Lua itself from /lib/liblua.so. /bin/lua's
 * own mgf module is part of /bin/lua, so lmgf.c gives the script the part
 * of it the viewer uses, with the same names.
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <gfx.h>
#include <mgf.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "meshview.h"

/* Lua, GLU's mipmaps and the loaders want more than the 16 KiB default. */
const size_t posix_stack_size = 1024 * 1024;

static int traceback(lua_State *L)
{
    const char *msg = lua_tostring(L, 1);
    luaL_traceback(L, L, msg ? msg : "(error object is not a string)", 1);
    return 1;
}

/* Push a model path from the command line, made absolute: the script keeps
   its folder for the file dialogs, which take only an absolute one. */
static void push_path(lua_State *L, const char *p)
{
    char cwd[1024];
    if (p[0] == '/' || !getcwd(cwd, sizeof cwd)) {
        lua_pushstring(L, p);
        return;
    }
    while (p[0] == '.' && p[1] == '/')
        p += 2;
    lua_pushfstring(L, "%s%s%s", cwd, cwd[strlen(cwd) - 1] == '/' ? "" : "/", p);
}

static void preload(lua_State *L, const char *name, lua_CFunction open)
{
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "preload");
    lua_pushcfunction(L, open);
    lua_setfield(L, -2, name);
    lua_pop(L, 2);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: meshview script.lua [model...]\n");
        return 2;
    }
    mgf_init(argc, argv);
    lua_State *L = luaL_newstate();
    if (!L) {
        fprintf(stderr, "meshview: no memory for Lua\n");
        return 1;
    }
    luaL_openlibs(L);
    preload(L, "mgf", luaopen_mgf);
    preload(L, "gl", luaopen_gl);
    preload(L, "mesh", luaopen_mesh);

    /* arg, as /bin/lua gives it: arg[0] the script, then its arguments */
    lua_createtable(L, argc - 2, 1);
    for (int i = 1; i < argc; i++) {
        if (i == 1)
            lua_pushstring(L, argv[i]);
        else
            push_path(L, argv[i]);
        lua_rawseti(L, -2, i - 1);
    }
    lua_setglobal(L, "arg");

    lua_pushcfunction(L, traceback);
    int msgh = lua_gettop(L);
    int rc = luaL_loadfile(L, argv[1]);
    if (rc == LUA_OK) {
        for (int i = 2; i < argc; i++)
            push_path(L, argv[i]);
        rc = lua_pcall(L, argc - 2, 0, msgh);
    }
    if (rc != LUA_OK) {
        const char *msg = lua_tostring(L, -1);
        fprintf(stderr, "meshview: %s\n", msg ? msg : "error");
        char box[1024];
        snprintf(box, sizeof box, "The viewer stopped:\n%s", msg ? msg : "error");
        gfx_error(box);
    }
    lua_close(L);
    return rc == LUA_OK ? 0 : 1;
}
