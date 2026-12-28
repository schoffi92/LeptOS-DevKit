/* mod.c - a small C module for test.lua (Lua 5.1's API). */
#include <lua.h>
#include <lauxlib.h>

static int add(lua_State *L)
{
    lua_pushnumber(L, luaL_checknumber(L, 1) + luaL_checknumber(L, 2));
    return 1;
}

/* map(t, f): a new table of f(t[i]); calls back into Lua. */
static int map(lua_State *L)
{
    int n = (int)lua_objlen(L, 1);
    lua_createtable(L, n, 0);
    for (int i = 1; i <= n; i++) {
        lua_pushvalue(L, 2);
        lua_rawgeti(L, 1, i);
        lua_call(L, 1, 1);
        lua_rawseti(L, 3, i);
    }
    return 1;
}

int luaopen_mod(lua_State *L)
{
    static const luaL_Reg fns[] = { { "add", add }, { "map", map }, { NULL, NULL } };
    lua_newtable(L);
    luaL_register(L, NULL, fns);
    return 1;
}
