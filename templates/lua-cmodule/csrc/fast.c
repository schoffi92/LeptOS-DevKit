/*
 * fast.c - require "fast": myapp's own Lua module, in C. `make` builds it
 * as lib/lua/fast.so with leptos-cc -shared; in the pack, require "fast"
 * finds it there (lua/lua_api.md, "C modules").
 *
 * A module is a function luaopen_<name> that leaves the module's table on
 * the stack. Each function takes its arguments from the Lua stack, checks
 * them (luaL_check...), and pushes its results; it returns how many.
 */
#include "lua.h"
#include "lauxlib.h"

/* fast.sum(t): the sum of the numbers t[1], t[2], ... */
static int sum(lua_State *L)
{
    luaL_checktype(L, 1, LUA_TTABLE);
    lua_Number total = 0;
    lua_Integer n = luaL_len(L, 1);
    for (lua_Integer i = 1; i <= n; i++) {
        lua_geti(L, 1, i);
        if (!lua_isnumber(L, -1))
            return luaL_error(L, "fast.sum: item %I is not a number", i);
        total += lua_tonumber(L, -1);
        lua_pop(L, 1);
    }
    lua_pushnumber(L, total);
    return 1;
}

/* fast.clamp(x, lo, hi): x, but not below lo nor above hi */
static int clamp(lua_State *L)
{
    lua_Number x = luaL_checknumber(L, 1), lo = luaL_checknumber(L, 2), hi = luaL_checknumber(L, 3);
    luaL_argcheck(L, lo <= hi, 3, "hi is below lo");
    lua_pushnumber(L, x < lo ? lo : x > hi ? hi : x);
    return 1;
}

int luaopen_fast(lua_State *L)
{
    static const luaL_Reg funcs[] = {
        { "sum", sum }, { "clamp", clamp }, { NULL, NULL },
    };
    luaL_newlib(L, funcs);
    lua_pushliteral(L, "1.0");              /* the manifest's lua.modules checks it */
    lua_setfield(L, -2, "_VERSION");
    return 1;
}
