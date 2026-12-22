/*
 * lwin.c - the Lua module "win": one window with an OpenGL context, its
 * events, 2D drawing over the 3D picture, and the system dialogs.
 *
 *   win.open(800, 600, "Viewer", true)      -- resizable; GL is ready now
 *   ... gl.* calls ...
 *   win.present()                           -- the GL picture into the window
 *   win.fill(0, 0, 800, 24, 0x202830)       -- then the 2D interface over it
 *   win.text(8, 4, "Hello", 0xFFFFFF)
 *   win.show()                              -- on the screen
 *   local e = win.wait(30)                  -- an event, as gfx's Lua module gives them
 *
 * The events have the fields of LeptOS's own Lua gfx module
 * (devkit lua/lua_api.md), so a script reads like any gfx script.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#include <pwd.h>
#include <gfx.h>
#include <image.h>
#include <GL/gl.h>
#include <GL/lept.h>
#include "lua.h"
#include "lauxlib.h"
#include "meshview.h"

static struct gfx_window W;
static LGLcontext *ctx;
static int is_open;
unsigned meshview_gl_generation;

static void need_open(lua_State *L)
{
    if (!is_open)
        luaL_error(L, "no window: call win.open first");
}

static int w_open(lua_State *L)
{
    int w = (int)luaL_checkinteger(L, 1), h = (int)luaL_checkinteger(L, 2);
    const char *title = luaL_optstring(L, 3, "Lua");
    int resizable = lua_toboolean(L, 4);
    if (is_open)
        return luaL_error(L, "the window is open already");
    int rc = resizable ? gfx_open_resizable(&W, w, h, title) : gfx_open(&W, w, h, title);
    if (rc < 0) {
        lua_pushnil(L);
        lua_pushstring(L, "cannot open a window (no display?)");
        return 2;
    }
    ctx = lglCreateContext(W.width, W.height, LGL_DEPTH);
    if (!ctx) {
        gfx_close(&W);
        lua_pushnil(L);
        lua_pushstring(L, "no memory for the GL context");
        return 2;
    }
    lglMakeCurrent(ctx);
    meshview_gl_generation++;
    is_open = 1;
    gfx_request_focus(&W);
    lua_pushboolean(L, 1);
    return 1;
}

static int w_close(lua_State *L)
{
    (void)L;
    if (is_open) {
        lglMakeCurrent(NULL);
        lglDestroyContext(ctx);
        gfx_close(&W);
        meshview_gl_generation++;       /* the meshes' textures went with it */
        is_open = 0;
    }
    return 0;
}

static int w_size(lua_State *L)
{
    need_open(L);
    lua_pushinteger(L, W.width);
    lua_pushinteger(L, W.height);
    return 2;
}

static int w_focus(lua_State *L)
{
    need_open(L);
    gfx_request_focus(&W);
    return 0;
}

static int w_clock(lua_State *L)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    lua_pushnumber(L, ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6);
    return 1;
}

static void setb(lua_State *L, const char *k, int v)
{
    lua_pushboolean(L, v);
    lua_setfield(L, -2, k);
}

static void seti(lua_State *L, const char *k, lua_Integer v)
{
    lua_pushinteger(L, v);
    lua_setfield(L, -2, k);
}

/* win.wait([ms]): the next event; with ms, at most that long. */
static int w_wait(lua_State *L)
{
    need_open(L);
    lua_Integer ms = luaL_optinteger(L, 1, -1);
    struct gfx_event ev;
    if (ms < 0)
        gfx_wait(&W, &ev);
    else
        gfx_wait_timeout(&W, &ev, ms > 0 ? (uint64_t)ms : 1);   /* 0 would mean forever */
    lua_newtable(L);
    switch (ev.type) {
    case WIN_EVENT_KEY: {
        lua_pushliteral(L, "key");
        lua_setfield(L, -2, "type");
        seti(L, "scancode", ev.key.scancode);
        char u[5];
        if (ev.key.pressed && gfx_key_utf8(&ev.key, u) > 0) {
            lua_pushstring(L, u);
            lua_setfield(L, -2, "char");
        }
        setb(L, "pressed", ev.key.pressed);
        setb(L, "shift", ev.key.modifiers & INPUT_MOD_SHIFT);
        setb(L, "ctrl", ev.key.modifiers & INPUT_MOD_CTRL);
        setb(L, "alt", ev.key.modifiers & INPUT_MOD_ALT);
        setb(L, "extended", ev.key.extended);
        break;
    }
    case WIN_EVENT_MOUSE: {
        static const char *kinds[] = { "move", "press", "release", "wheel" };
        lua_pushliteral(L, "mouse");
        lua_setfield(L, -2, "type");
        seti(L, "x", ev.x);
        seti(L, "y", ev.y);
        lua_pushstring(L, ev.kind >= 0 && ev.kind < 4 ? kinds[ev.kind] : "move");
        lua_setfield(L, -2, "kind");
        setb(L, "left", ev.buttons & INPUT_BUTTON_LEFT);
        setb(L, "right", ev.buttons & INPUT_BUTTON_RIGHT);
        setb(L, "middle", ev.buttons & INPUT_BUTTON_MIDDLE);
        if (ev.kind == WIN_MOUSE_WHEEL)
            seti(L, "wheel", ev.wheel);
        break;
    }
    case WIN_EVENT_CLOSE:
        lua_pushliteral(L, "close");
        lua_setfield(L, -2, "type");
        break;
    case WIN_EVENT_FOCUS:
        lua_pushliteral(L, "focus");
        lua_setfield(L, -2, "type");
        setb(L, "focused", ev.focused);
        break;
    case WIN_EVENT_RESIZE:
        /* the window has its new pixels already; the GL buffers follow */
        lglResizeBuffers(ctx, W.width, W.height);
        lua_pushliteral(L, "resize");
        lua_setfield(L, -2, "type");
        seti(L, "width", W.width);
        seti(L, "height", W.height);
        break;
    case WIN_EVENT_LOOK:
        lua_pushliteral(L, "look");
        lua_setfield(L, -2, "type");
        lua_pushstring(L, ev.theme);
        lua_setfield(L, -2, "theme");
        break;
    case GFX_EVENT_TIMEOUT:
        lua_pushliteral(L, "timeout");
        lua_setfield(L, -2, "type");
        break;
    default:
        lua_pushliteral(L, "other");
        lua_setfield(L, -2, "type");
        break;
    }
    return 1;
}

/* The GL picture into the window's pixels (not yet on the screen). */
static int w_present(lua_State *L)
{
    need_open(L);
    glFinish();
    lglCopyToXRGB(ctx, W.pixels, W.width, W.width, W.height);
    gfx_damage(&W, 0, 0, W.width, W.height);
    return 0;
}

static int w_show(lua_State *L)
{
    need_open(L);
    gfx_show(&W);
    return 0;
}

static int w_fill(lua_State *L)
{
    need_open(L);
    gfx_fill(&W, (int)luaL_checkinteger(L, 1), (int)luaL_checkinteger(L, 2),
             (int)luaL_checkinteger(L, 3), (int)luaL_checkinteger(L, 4),
             (uint32_t)luaL_checkinteger(L, 5));
    return 0;
}

/* win.blend(x, y, w, h, color, alpha): a see-through rectangle, alpha 0..255. */
static int w_blend(lua_State *L)
{
    need_open(L);
    int x = (int)luaL_checkinteger(L, 1), y = (int)luaL_checkinteger(L, 2),
        w = (int)luaL_checkinteger(L, 3), h = (int)luaL_checkinteger(L, 4);
    uint32_t c = (uint32_t)luaL_checkinteger(L, 5);
    int a = (int)luaL_optinteger(L, 6, 160);
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > W.width ? W.width : x + w, y1 = y + h > W.height ? W.height : y + h;
    if (x1 <= x0 || y1 <= y0)
        return 0;
    uint32_t cr = (c >> 16) & 255, cg = (c >> 8) & 255, cb = c & 255;
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *p = W.pixels + (size_t)yy * W.width + x0;
        for (int xx = x0; xx < x1; xx++, p++) {
            uint32_t d = *p;
            uint32_t r = (((d >> 16) & 255) * (255 - a) + cr * a) / 255;
            uint32_t g = (((d >> 8) & 255) * (255 - a) + cg * a) / 255;
            uint32_t b = ((d & 255) * (255 - a) + cb * a) / 255;
            *p = r << 16 | g << 8 | b;
        }
    }
    gfx_damage(&W, x0, y0, x1 - x0, y1 - y0);
    return 0;
}

static int w_text(lua_State *L)
{
    need_open(L);
    gfx_text(&W, (int)luaL_checkinteger(L, 1), (int)luaL_checkinteger(L, 2),
             luaL_checkstring(L, 3), (uint32_t)luaL_checkinteger(L, 4),
             (int)luaL_optinteger(L, 5, gfx_font_scale(&W)));
    return 0;
}

static int w_textwidth(lua_State *L)
{
    need_open(L);
    lua_pushinteger(L, gfx_text_width(&W, luaL_checkstring(L, 1),
                                      (int)luaL_optinteger(L, 2, gfx_font_scale(&W))));
    return 1;
}

static int w_fontscale(lua_State *L)
{
    need_open(L);
    lua_pushinteger(L, gfx_font_scale(&W));
    return 1;
}

/* win.savepng(path, x, y, w, h): that part of the GL picture as a PNG
   (window coordinates, top-left). true, or nil and why. */
static int w_savepng(lua_State *L)
{
    need_open(L);
    const char *path = luaL_checkstring(L, 1);
    int x = (int)luaL_optinteger(L, 2, 0), y = (int)luaL_optinteger(L, 3, 0);
    int w = (int)luaL_optinteger(L, 4, W.width), h = (int)luaL_optinteger(L, 5, W.height);
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W.width) w = W.width - x;
    if (y + h > W.height) h = W.height - y;
    if (w <= 0 || h <= 0)
        return luaL_error(L, "nothing to save");
    uint32_t *all = malloc((size_t)W.width * W.height * 4);
    uint8_t *rgba = malloc((size_t)w * h * 4);
    if (!all || !rgba) {
        free(all);
        free(rgba);
        return luaL_error(L, "out of memory");
    }
    lglCopyToXRGB(ctx, all, W.width, W.width, W.height);
    for (int yy = 0; yy < h; yy++)
        for (int xx = 0; xx < w; xx++) {
            uint32_t p = all[(size_t)(y + yy) * W.width + x + xx];
            uint8_t *o = rgba + ((size_t)yy * w + xx) * 4;
            o[0] = p >> 16; o[1] = p >> 8; o[2] = p; o[3] = 255;
        }
    int rc = image_save_png(path, w, h, rgba, 0);
    free(all);
    free(rgba);
    if (rc < 0) {
        lua_pushnil(L);
        lua_pushstring(L, image_strerror(rc));
        return 2;
    }
    lua_pushboolean(L, 1);
    return 1;
}

/* ---- dialogs ---- */

static int path_result(lua_State *L, int rc, const char *out)
{
    if (rc == 0) {
        lua_pushstring(L, out);
        return 1;
    }
    lua_pushnil(L);
    if (rc < 0) {
        lua_pushstring(L, "the dialog could not start");
        return 2;
    }
    return 1;
}

static int w_openfile(lua_State *L)
{
    char out[1024];
    int rc = gfx_open_file(luaL_optstring(L, 1, "*"), luaL_optstring(L, 2, NULL), out, sizeof out);
    return path_result(L, rc, out);
}

static int w_savefile(lua_State *L)
{
    char out[1024];
    int rc = gfx_save_file(luaL_optstring(L, 1, "*"), luaL_optstring(L, 2, NULL), out, sizeof out);
    return path_result(L, rc, out);
}

static int w_message(lua_State *L)
{
    const char *text = luaL_checkstring(L, 1);
    const char *level = luaL_optstring(L, 2, "info");
    const char *buttons = luaL_optstring(L, 3, "ok");
    lua_pushboolean(L, gfx_message(level, buttons, text) == 0);
    return 1;
}

static int w_input(lua_State *L)
{
    char out[1024];
    int rc = gfx_input(luaL_checkstring(L, 1), luaL_optstring(L, 2, ""), out, sizeof out);
    return path_result(L, rc, out);
}

static int w_home(lua_State *L)
{
    struct passwd *pw = getpwuid(getuid());
    if (!pw || !pw->pw_dir)
        return 0;
    lua_pushstring(L, pw->pw_dir);
    return 1;
}

int luaopen_win(lua_State *L)
{
    static const luaL_Reg funcs[] = {
        { "open", w_open }, { "close", w_close }, { "size", w_size }, { "focus", w_focus },
        { "clock", w_clock }, { "wait", w_wait }, { "present", w_present }, { "show", w_show },
        { "fill", w_fill }, { "blend", w_blend }, { "text", w_text },
        { "textwidth", w_textwidth }, { "fontscale", w_fontscale }, { "savepng", w_savepng },
        { "openfile", w_openfile }, { "savefile", w_savefile }, { "message", w_message },
        { "input", w_input }, { "home", w_home }, { NULL, NULL },
    };
    luaL_newlib(L, funcs);
    return 1;
}
