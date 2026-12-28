/*
 * luahost.c - a LeptOS program that runs a Lua script with the C modules
 * chesscore and lsqlite linked in, for run.sh: LeptOS's /bin/lua is not in
 * the devkit, and leptrun cannot dlopen. It asks for no stack of its own,
 * so it has LeptOS's 16 KiB, the least a module can meet.
 *
 * The simulator runs no lock service and leptrun no CPU clock: fcntl's
 * locks (always granted: there is one process) and clock() are stood in for
 * here. What LeptOS's locks do for SQLite is ports/sqlite's business.
 */
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
#include "lua.h"
#include "lualib.h"
#include "lauxlib.h"

int luaopen_chesscore(lua_State *);
int luaopen_lsqlite(lua_State *);

int fcntl(int fd, int cmd, ...) { (void)fd; (void)cmd; return 0; }

clock_t clock(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (clock_t)(t.tv_sec * CLOCKS_PER_SEC + t.tv_nsec / (1000000000 / CLOCKS_PER_SEC));
}

/* sys.mkdir, as LeptOS's Lua has it */
static int l_mkdir(lua_State *L)
{
    return luaL_fileresult(L, mkdir(luaL_checkstring(L, 1), 0755) == 0, lua_tostring(L, 1));
}
static int open_sys(lua_State *L)
{
    lua_newtable(L);
    lua_pushcfunction(L, l_mkdir); lua_setfield(L, -2, "mkdir");
    return 1;
}

int main(int argc, char **argv)
{
    lua_State *L = luaL_newstate();
    if (!L || argc < 3) return 2;
    luaL_openlibs(L);
    luaL_getsubtable(L, LUA_REGISTRYINDEX, LUA_PRELOAD_TABLE);
    lua_pushcfunction(L, luaopen_chesscore); lua_setfield(L, -2, "chesscore");
    lua_pushcfunction(L, luaopen_lsqlite); lua_setfield(L, -2, "lsqlite");
    lua_pushcfunction(L, open_sys); lua_setfield(L, -2, "sys");
    lua_pop(L, 1);
    lua_newtable(L);
    lua_pushstring(L, argv[2]); lua_seti(L, -2, 1);
    lua_setglobal(L, "arg");
    if (luaL_dostring(L, "package.path = 'src/?.lua;tests/host/?.lua' io.stdout:setvbuf('no')") || luaL_dofile(L, argv[1])) {
        fprintf(stderr, "luahost: %s\n", lua_tostring(L, -1));
        return 1;
    }
    return 0;
}
