/*
 * lsqlite.c - require "lsqlite": SQLite for Lua, as a LeptOS library pack
 * (lsqlite.lapp puts it in /lib/lua, where every Lua app finds it).
 *
 *   local lsqlite = require "lsqlite"
 *   local db = assert(lsqlite.open(path))      -- made if missing
 *   db:exec("CREATE TABLE t (a, b)")           -- statements, no results
 *   db:run("INSERT INTO t VALUES (?, ?)", 1, "x")   -- rows changed, last rowid
 *   for _, r in ipairs(db:rows("SELECT a, b FROM t WHERE a > ?", 0)) do
 *       print(r.a, r.b)                        -- NULL: nil
 *   end
 *   db:close()
 *
 * What SQLite refuses comes back as nil, message; wrong arguments are Lua
 * errors. Values: integer, float, string (as TEXT), boolean (1, 0), nil.
 *
 * SQLite needs more stack than a LeptOS program may have (16 KiB unless it
 * asks), so each open database has a thread with a stack of its own that
 * does the work, while the caller waits.
 */
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"
#include "sqlite3.h"

#define TYPE "lsqlite.db"
#define STACK (512 * 1024)

struct db {
    sqlite3 *h;
    sqlite3_stmt *st;                       /* the one statement being run */
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t cond;
    void (*job)(struct db *);
    int quit, started;
    const char *sql, *tail, *path;          /* the job's arguments ... */
    int rc;                                 /* ... and result */
};

static void *worker(void *arg)
{
    struct db *d = arg;
    pthread_mutex_lock(&d->lock);
    while (!d->quit) {
        if (d->job) {
            d->job(d);
            d->job = NULL;
            pthread_cond_broadcast(&d->cond);
        } else pthread_cond_wait(&d->cond, &d->lock);
    }
    pthread_mutex_unlock(&d->lock);
    return NULL;
}

static int call(struct db *d, void (*job)(struct db *))
{
    pthread_mutex_lock(&d->lock);
    d->job = job;
    pthread_cond_broadcast(&d->cond);
    while (d->job) pthread_cond_wait(&d->cond, &d->lock);
    pthread_mutex_unlock(&d->lock);
    return d->rc;
}

static void job_open(struct db *d)
{
    d->rc = sqlite3_open_v2(d->path, &d->h, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);
    if (d->rc == SQLITE_OK) sqlite3_busy_timeout(d->h, 2000);
}
static void job_close(struct db *d)
{
    sqlite3_finalize(d->st);
    d->st = NULL;
    d->rc = sqlite3_close_v2(d->h);
    d->h = NULL;
}
static void job_exec(struct db *d) { d->rc = sqlite3_exec(d->h, d->sql, NULL, NULL, NULL); }
static void job_prepare(struct db *d) { d->rc = sqlite3_prepare_v2(d->h, d->sql, -1, &d->st, &d->tail); }
static void job_step(struct db *d) { d->rc = sqlite3_step(d->st); }
static void job_finalize(struct db *d) { d->rc = sqlite3_finalize(d->st); d->st = NULL; }

static void end_worker(struct db *d)
{
    if (!d->started) return;
    pthread_mutex_lock(&d->lock);
    d->quit = 1;
    pthread_cond_broadcast(&d->cond);
    pthread_mutex_unlock(&d->lock);
    pthread_join(d->thread, NULL);
    pthread_cond_destroy(&d->cond);
    pthread_mutex_destroy(&d->lock);
    d->started = 0;
}

static int l_open(lua_State *L)
{
    const char *path = luaL_checkstring(L, 1);
    struct db *d = lua_newuserdatauv(L, sizeof *d, 0);
    memset(d, 0, sizeof *d);
    luaL_setmetatable(L, TYPE);
    pthread_mutex_init(&d->lock, NULL);
    pthread_cond_init(&d->cond, NULL);
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, STACK);
    int e = pthread_create(&d->thread, &a, worker, d);
    pthread_attr_destroy(&a);
    if (e) {
        luaL_pushfail(L);
        lua_pushliteral(L, "no thread for SQLite");
        return 2;
    }
    d->started = 1;
    d->path = path;
    if (call(d, job_open) != SQLITE_OK) {
        luaL_pushfail(L);
        lua_pushfstring(L, "%s: %s", path, d->h ? sqlite3_errmsg(d->h) : "out of memory");
        call(d, job_close);
        end_worker(d);
        return 2;
    }
    return 1;
}

static struct db *self(lua_State *L)
{
    struct db *d = luaL_checkudata(L, 1, TYPE);
    if (!d->h) luaL_error(L, "the database is closed");
    return d;
}

static int l_close(lua_State *L)
{
    struct db *d = luaL_checkudata(L, 1, TYPE);
    if (d->h) call(d, job_close);
    end_worker(d);
    lua_pushboolean(L, 1);
    return 1;
}

static int failed(lua_State *L, struct db *d)
{
    luaL_pushfail(L);
    lua_pushstring(L, sqlite3_errmsg(d->h));
    if (d->st) call(d, job_finalize);
    return 2;
}

static int l_exec(lua_State *L)
{
    struct db *d = self(L);
    d->sql = luaL_checkstring(L, 2);
    if (call(d, job_exec) != SQLITE_OK) return failed(L, d);
    lua_pushboolean(L, 1);
    return 1;
}

/* One statement with its arguments. 0, or -1 with d's error set. */
static int start(lua_State *L, struct db *d)
{
    int given = lua_gettop(L) - 2;
    d->sql = luaL_checkstring(L, 2);
    for (int i = 1; i <= given; i++) {
        int t = lua_type(L, i + 2);
        luaL_argcheck(L, t == LUA_TNIL || t == LUA_TBOOLEAN || t == LUA_TNUMBER || t == LUA_TSTRING, i + 2,
                      "nil, boolean, number or string expected");
    }
    /* left by a Lua error (out of memory) in rows() */
    if (d->st) call(d, job_finalize);
    if (call(d, job_prepare) != SQLITE_OK) return -1;
    if (!d->st) return luaL_error(L, "no SQL statement");
    int more = 0, want = sqlite3_bind_parameter_count(d->st);
    for (const char *c = d->tail; *c; c++) if (!strchr(" \t\r\n;", *c)) more = 1;
    if (more || want != given) {
        call(d, job_finalize);
        return more ? luaL_error(L, "more than one SQL statement: use exec")
                    : luaL_error(L, "the statement has %d parameters, %d given", want, given);
    }
    for (int i = 1; i <= given; i++) {
        int at = i + 2;
        size_t len;
        switch (lua_type(L, at)) {
        case LUA_TBOOLEAN: sqlite3_bind_int(d->st, i, lua_toboolean(L, at)); break;
        case LUA_TNUMBER:
            if (lua_isinteger(L, at)) sqlite3_bind_int64(d->st, i, lua_tointeger(L, at));
            else sqlite3_bind_double(d->st, i, lua_tonumber(L, at));
            break;
        case LUA_TSTRING: {
            const char *s = lua_tolstring(L, at, &len);
            sqlite3_bind_text(d->st, i, s, (int)len, SQLITE_TRANSIENT);
            break;
        }
        default: sqlite3_bind_null(d->st, i);
        }
    }
    return 0;
}

static int l_run(lua_State *L)
{
    struct db *d = self(L);
    if (start(L, d) < 0) return failed(L, d);
    while (call(d, job_step) == SQLITE_ROW) { }
    if (d->rc != SQLITE_DONE) return failed(L, d);
    call(d, job_finalize);
    lua_pushinteger(L, sqlite3_changes(d->h));
    lua_pushinteger(L, sqlite3_last_insert_rowid(d->h));
    return 2;
}

static int l_rows(lua_State *L)
{
    struct db *d = self(L);
    if (start(L, d) < 0) return failed(L, d);
    lua_newtable(L);
    int out = lua_gettop(L), n = sqlite3_column_count(d->st);
    lua_Integer k = 0;
    while (call(d, job_step) == SQLITE_ROW) {
        lua_createtable(L, 0, n);
        for (int i = 0; i < n; i++) {
            switch (sqlite3_column_type(d->st, i)) {
            case SQLITE_INTEGER: lua_pushinteger(L, sqlite3_column_int64(d->st, i)); break;
            case SQLITE_FLOAT: lua_pushnumber(L, sqlite3_column_double(d->st, i)); break;
            case SQLITE_NULL: continue;
            default: {
                const char *s = sqlite3_column_blob(d->st, i);
                lua_pushlstring(L, s ? s : "", (size_t)sqlite3_column_bytes(d->st, i));
            }
            }
            lua_setfield(L, -2, sqlite3_column_name(d->st, i));
        }
        lua_seti(L, out, ++k);
    }
    if (d->rc != SQLITE_DONE) return failed(L, d);
    call(d, job_finalize);
    return 1;
}

int luaopen_lsqlite(lua_State *L)
{
    static const luaL_Reg methods[] = {
        { "exec", l_exec }, { "run", l_run }, { "rows", l_rows }, { "close", l_close },
        { "__gc", l_close }, { "__close", l_close }, { NULL, NULL },
    };
    static const luaL_Reg funcs[] = { { "open", l_open }, { NULL, NULL } };
    luaL_newmetatable(L, TYPE);
    luaL_setfuncs(L, methods, 0);
    lua_pushvalue(L, -1); lua_setfield(L, -2, "__index");
    lua_pop(L, 1);
    luaL_newlib(L, funcs);
    lua_pushliteral(L, "1.0");
    lua_setfield(L, -2, "_VERSION");
    lua_pushstring(L, sqlite3_libversion());
    lua_setfield(L, -2, "SQLITE");
    lua_newtable(L);                        /* lua -m lsqlite */
    lua_pushliteral(L, "SQLite databases"); lua_seti(L, -2, 1);
    lua_pushliteral(L, "open(path): a database, made if missing; it has exec(sql), run(sql, ...), rows(sql, ...), close()");
    lua_setfield(L, -2, "open");
    lua_setfield(L, -2, "_DOC");
    return 1;
}
