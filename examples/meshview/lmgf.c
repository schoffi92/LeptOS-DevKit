/*
 * lmgf.c - the Lua module "mgf" in meshview's own Lua: a subset of the
 * mgf module of LeptOS's /bin/lua (devkit lua/lua_api.md, "mgf"), with
 * its names, arguments, signals and behaviour, so main.lua reads as any
 * lua-mgf app:
 *
 *   local mgf = require "mgf"
 *   local win = mgf.window("Viewer", 800, 600, "resizable")
 *   win:vbox():button("&Open"):on("clicked", function(b) ... end)
 *   mgf.run()
 *
 * Why a copy: /bin/lua's mgf is built into /bin/lua, and Lua on LeptOS
 * cannot load modules written in C. A program that runs Lua itself, as
 * meshview does to give its script GL and meshes, brings its own. This one
 * binds what main.lua uses; anything else is as in the full module.
 *
 * As there: a widget is a userdata, the same one each time it comes back,
 * holding the program's own fields too (w.count = 3). Once destroyed,
 * w:alive() is false and its methods raise an error. A handler's error
 * stops mgf.run and comes out of it, with the handler's traceback.
 *
 * Plus meshview's widget glview (glview.c): parent:glview(), a view drawn
 * with GL by v:on_draw(fn), its input to v:on_input(fn).
 */
#include <stdlib.h>
#include <string.h>
#include <mgf.h>
#include <image.h>
#include "lua.h"
#include "lauxlib.h"
#include "meshview.h"

#define WIDGET_MT "mgf.widget"
#define MENU_MT   "mgf.menu"

/* A handler: the Lua function (a registry reference) for one signal. */
struct conn {
    struct conn *next;
    int ref;
};

struct lwidget {
    MgfWidget *w;                       /* NULL once destroyed */
    struct conn *conns;                 /* freed with the widget */
};

struct lmenu {
    MgfMenu *m;
    int given;                          /* to a menu bar: freed with it */
};

struct ltimer {
    struct ltimer *next;
    int id, ref, repeat;
};

static lua_State *ML;                   /* the main thread: handlers run in it */
static int widgets_ref = LUA_NOREF;     /* registry: MgfWidget * -> its userdata */
static int pending = LUA_NOREF;         /* a handler's error, for run to raise */
static struct ltimer *timers;

/* ---- calling Lua from MGF ---- */

static int traceback(lua_State *L)
{
    const char *msg = lua_tostring(L, 1);
    luaL_traceback(L, L, msg ? msg : "(error object is not a string)", 1);
    return 1;
}

/* Call the function under nargs arguments on L's top. An error is kept for
   mgf.run to raise (the first one), and stops the loop. 0, or -1. */
static int call(lua_State *L, int nargs, int nresults)
{
    int fn = lua_gettop(L) - nargs;
    lua_pushcfunction(L, traceback);
    lua_insert(L, fn);
    int rc = lua_pcall(L, nargs, nresults, fn);
    lua_remove(L, fn);
    if (rc == LUA_OK)
        return 0;
    if (pending == LUA_NOREF)
        pending = luaL_ref(L, LUA_REGISTRYINDEX);
    else
        lua_pop(L, 1);
    mgf_quit(1);
    return -1;
}

/* A handler failed while L called into MGF: raise its error now. */
static void raise_pending(lua_State *L)
{
    if (pending == LUA_NOREF)
        return;
    lua_rawgeti(L, LUA_REGISTRYINDEX, pending);
    luaL_unref(L, LUA_REGISTRYINDEX, pending);
    pending = LUA_NOREF;
    lua_error(L);
}

/* ---- widgets as userdata ---- */

static void on_destroyed(MgfWidget *w, void *data)
{
    struct lwidget *u = data;
    /* After lua_close the userdata u is freed memory (closing() ran first,
       before Lua freed anything): touch nothing. The program is ending. */
    if (!ML)
        return;
    for (struct conn *c = u->conns, *n; c; c = n) {
        n = c->next;
        luaL_unref(ML, LUA_REGISTRYINDEX, c->ref);
        free(c);
    }
    u->conns = NULL;
    u->w = NULL;
    lua_rawgeti(ML, LUA_REGISTRYINDEX, widgets_ref);
    lua_pushnil(ML);
    lua_rawsetp(ML, -2, w);
    lua_pop(ML, 1);
}

/* The userdata of w (made the first time), or nil. */
static void push_widget(lua_State *L, MgfWidget *w)
{
    if (!w) {
        lua_pushnil(L);
        return;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, widgets_ref);
    if (lua_rawgetp(L, -1, w) != LUA_TNIL) {
        lua_remove(L, -2);
        return;
    }
    lua_pop(L, 1);
    struct lwidget *u = lua_newuserdatauv(L, sizeof *u, 1);
    u->w = w;
    u->conns = NULL;
    luaL_setmetatable(L, WIDGET_MT);
    lua_newtable(L);                    /* the program's own fields */
    lua_setiuservalue(L, -2, 1);
    lua_pushvalue(L, -1);
    lua_rawsetp(L, -3, w);              /* kept while the widget lives */
    lua_remove(L, -2);
    mgf_on(w, MGF_DESTROYED, on_destroyed, u);
}

static struct lwidget *check_ud(lua_State *L, int i)
{
    return luaL_checkudata(L, i, WIDGET_MT);
}

static MgfWidget *checkw(lua_State *L, int i)
{
    struct lwidget *u = check_ud(L, i);
    if (!u->w)
        luaL_error(L, "mgf: this widget was destroyed");
    return u->w;
}

static const char *class_of(MgfWidget *w)
{
    const MgfClass *c = mgf_class(w);
    return c && c->name ? c->name : "";
}

static int made(lua_State *L, MgfWidget *w)
{
    if (!w)
        return luaL_error(L, "mgf: the widget could not be made");
    push_widget(L, w);
    return 1;
}

/* ---- signals ---- */

static const struct { const char *name; int signal; } signals[] = {
    { "clicked", MGF_CLICKED }, { "changed", MGF_CHANGED }, { "activated", MGF_ACTIVATED },
    { "close", MGF_CLOSE }, { "resized", MGF_RESIZED }, { "focus_in", MGF_FOCUS_IN },
    { "focus_out", MGF_FOCUS_OUT }, { "sorted", MGF_SORTED }, { "expanding", MGF_EXPANDING },
    { "context", MGF_CONTEXT },
    /* Qt's names, as in .ui forms */
    { "toggled", MGF_CHANGED }, { "valueChanged", MGF_CHANGED }, { "textChanged", MGF_CHANGED },
    { "currentIndexChanged", MGF_CHANGED }, { "returnPressed", MGF_ACTIVATED },
    { "itemActivated", MGF_ACTIVATED },
};

static void on_signal(MgfWidget *w, void *data)
{
    struct conn *c = data;
    if (!ML)
        return;
    lua_rawgeti(ML, LUA_REGISTRYINDEX, c->ref);
    push_widget(ML, w);
    call(ML, 1, 0);
}

/* The function at index fn as a handler of w's: kept until w goes. */
static struct conn *connect(lua_State *L, struct lwidget *u, int fn)
{
    luaL_checktype(L, fn, LUA_TFUNCTION);
    struct conn *c = malloc(sizeof *c);
    if (!c)
        luaL_error(L, "mgf: out of memory");
    lua_pushvalue(L, fn);
    c->ref = luaL_ref(L, LUA_REGISTRYINDEX);
    c->next = u->conns;
    u->conns = c;
    return c;
}

static int w_on(lua_State *L)
{
    MgfWidget *w = checkw(L, 1);
    const char *name = luaL_checkstring(L, 2);
    for (size_t i = 0; i < sizeof signals / sizeof signals[0]; i++)
        if (strcmp(name, signals[i].name) == 0) {
            mgf_on(w, signals[i].signal, on_signal, connect(L, check_ud(L, 1), 3));
            lua_settop(L, 1);
            return 1;
        }
    return luaL_error(L, "mgf: no signal named '%s'", name);
}

static int w_cancel(lua_State *L)
{
    mgf_cancel(checkw(L, 1));
    return 0;
}

/* win:shortcut("Ctrl+S", fn): fn(win) when the keys are pressed in it. */
static int w_shortcut(lua_State *L)
{
    MgfWidget *w = checkw(L, 1);
    const char *keys = luaL_checkstring(L, 2);
    MgfKeyCombo k;
    if (mgf_parse_shortcut(keys, &k) < 0)
        return luaL_error(L, "mgf: '%s' is not a shortcut", keys);
    mgf_shortcut(w, keys, on_signal, connect(L, check_ud(L, 1), 3));
    return 0;
}

/* ---- making widgets: parent:vbox() ... ---- */

#define MAKER(name, expr) \
    static int w_##name(lua_State *L) { MgfWidget *p = checkw(L, 1); (void)p; return made(L, expr); }

MAKER(vbox, mgf_vbox(p))
MAKER(hbox, mgf_hbox(p))
MAKER(form, mgf_form(p))
MAKER(panel, mgf_panel(p))
MAKER(groupbox, mgf_groupbox(p, luaL_checkstring(L, 2)))
MAKER(label, mgf_label(p, luaL_optstring(L, 2, "")))
MAKER(button, mgf_button(p, luaL_checkstring(L, 2)))
MAKER(checkbox, mgf_checkbox(p, luaL_checkstring(L, 2), lua_toboolean(L, 3)))
MAKER(combobox, mgf_combobox(p))
MAKER(spinbox, mgf_spinbox(p, (int)luaL_checkinteger(L, 2), (int)luaL_checkinteger(L, 3),
                           (int)luaL_optinteger(L, 4, luaL_checkinteger(L, 2))))
MAKER(slider, mgf_slider(p, (int)luaL_checkinteger(L, 2), (int)luaL_checkinteger(L, 3),
                         (int)luaL_optinteger(L, 4, luaL_checkinteger(L, 2)),
                         lua_toboolean(L, 5) ? MGF_VERTICAL : 0))
MAKER(separator, mgf_separator(p))
MAKER(spacer, mgf_spacer(p))
MAKER(menubar, mgf_menubar(p))
MAKER(statusbar, mgf_statusbar(p))
MAKER(tabs, mgf_tabs(p))
MAKER(glview, glview_new(p))

/* ---- layout: each returns the widget, so they chain ---- */

static int w_set_stretch(lua_State *L)
{
    mgf_set_stretch(checkw(L, 1), (int)luaL_checkinteger(L, 2));
    lua_settop(L, 1);
    return 1;
}

static int w_set_spacing(lua_State *L)
{
    mgf_set_spacing(checkw(L, 1), (int)luaL_checkinteger(L, 2));
    lua_settop(L, 1);
    return 1;
}

static int w_set_margins(lua_State *L)
{
    mgf_set_margins(checkw(L, 1), (int)luaL_checkinteger(L, 2));
    lua_settop(L, 1);
    return 1;
}

static int w_set_align(lua_State *L)
{
    static const char *const names[] = { "fill", "start", "center", "end", NULL };
    static const int aligns[] = { MGF_ALIGN_FILL, MGF_ALIGN_START, MGF_ALIGN_CENTER, MGF_ALIGN_END };
    mgf_set_align(checkw(L, 1), aligns[luaL_checkoption(L, 2, NULL, names)]);
    lua_settop(L, 1);
    return 1;
}

static int w_set_size_hint(lua_State *L)
{
    mgf_set_size_hint(checkw(L, 1), (int)luaL_checkinteger(L, 2), (int)luaL_checkinteger(L, 3));
    lua_settop(L, 1);
    return 1;
}

/* form:row("&Label", field): the label */
static int w_row(lua_State *L)
{
    MgfWidget *form = checkw(L, 1);
    const char *label = luaL_checkstring(L, 2);
    return made(L, mgf_form_row(form, label, checkw(L, 3)));
}

/* ---- every widget ---- */

static int w_alive(lua_State *L)
{
    lua_pushboolean(L, check_ud(L, 1)->w != NULL);
    return 1;
}

static int w_text(lua_State *L)
{
    lua_pushstring(L, mgf_text(checkw(L, 1)));
    return 1;
}

static int w_set_text(lua_State *L)
{
    mgf_set_text(checkw(L, 1), luaL_checkstring(L, 2));
    raise_pending(L);
    return 0;
}

static int w_class(lua_State *L)
{
    lua_pushstring(L, class_of(checkw(L, 1)));
    return 1;
}

static int w_parent(lua_State *L)
{
    push_widget(L, mgf_parent(checkw(L, 1)));
    return 1;
}

static int w_window(lua_State *L)
{
    push_widget(L, mgf_window_of(checkw(L, 1)));
    return 1;
}

static int w_enabled(lua_State *L)
{
    lua_pushboolean(L, mgf_enabled(checkw(L, 1)));
    return 1;
}

static int w_set_enabled(lua_State *L)
{
    mgf_set_enabled(checkw(L, 1), lua_toboolean(L, 2));
    return 0;
}

static int w_visible(lua_State *L)
{
    lua_pushboolean(L, mgf_visible(checkw(L, 1)));
    return 1;
}

static int w_set_visible(lua_State *L)
{
    mgf_set_visible(checkw(L, 1), lua_toboolean(L, 2));
    return 0;
}

static int w_focus(lua_State *L)
{
    mgf_set_focus(checkw(L, 1));
    raise_pending(L);
    return 0;
}

static int w_focused(lua_State *L)
{
    lua_pushboolean(L, mgf_focused(checkw(L, 1)));
    return 1;
}

static int w_checked(lua_State *L)
{
    lua_pushboolean(L, mgf_checked(checkw(L, 1)));
    return 1;
}

static int w_set_checked(lua_State *L)
{
    mgf_set_checked(checkw(L, 1), lua_toboolean(L, 2));
    raise_pending(L);
    return 0;
}

/* A number; for a combo box its current item, from 1 (nil: none). */
static int w_value(lua_State *L)
{
    MgfWidget *w = checkw(L, 1);
    if (strcmp(class_of(w), "combobox") == 0) {
        int i = mgf_combo_current(w);
        if (i < 0)
            lua_pushnil(L);
        else
            lua_pushinteger(L, i + 1);
    } else {
        lua_pushinteger(L, mgf_value(w));
    }
    return 1;
}

static int w_set_value(lua_State *L)
{
    MgfWidget *w = checkw(L, 1);
    if (strcmp(class_of(w), "combobox") == 0)
        mgf_combo_set_current(w, lua_isnoneornil(L, 2) ? -1 : (int)luaL_checkinteger(L, 2) - 1);
    else
        mgf_set_value(w, (int)luaL_checkinteger(L, 2));
    raise_pending(L);
    return 0;
}

static int w_set_range(lua_State *L)
{
    mgf_set_range(checkw(L, 1), (int)luaL_checkinteger(L, 2), (int)luaL_checkinteger(L, 3));
    raise_pending(L);
    return 0;
}

static int w_geometry(lua_State *L)
{
    MgfRect r = mgf_geometry(checkw(L, 1));
    lua_pushinteger(L, r.x);
    lua_pushinteger(L, r.y);
    lua_pushinteger(L, r.w);
    lua_pushinteger(L, r.h);
    return 4;
}

/* Paint it again; a glview draws again too. */
static int w_update(lua_State *L)
{
    MgfWidget *w = checkw(L, 1);
    if (glview_is(w))
        glview_redraw(w);
    else
        mgf_update(w);
    return 0;
}

/* Paint what changed in its window now (before a long piece of work). */
static int w_repaint(lua_State *L)
{
    mgf_repaint(mgf_window_of(checkw(L, 1)));
    return 0;
}

static int w_destroy(lua_State *L)
{
    struct lwidget *u = check_ud(L, 1);
    if (u->w)
        mgf_destroy(u->w);
    return 0;
}

static int w_close(lua_State *L)
{
    mgf_close(mgf_window_of(checkw(L, 1)));
    return 0;
}

/* ---- by class: bar:add(title, menu), combo:add(text), tabs:add(title),
   status:message ---- */

static struct lmenu *check_menu(lua_State *L, int i)
{
    return luaL_checkudata(L, i, MENU_MT);
}

static int w_add(lua_State *L)
{
    MgfWidget *w = checkw(L, 1);
    const char *cls = class_of(w);
    if (strcmp(cls, "menubar") == 0) {
        const char *title = luaL_checkstring(L, 2);
        struct lmenu *m = check_menu(L, 3);
        if (m->given || !m->m)
            return luaL_error(L, "mgf: this menu is in use already");
        mgf_menubar_add(w, title, m->m);
        m->given = 1;
        return 0;
    }
    if (strcmp(cls, "combobox") == 0) {
        lua_pushinteger(L, mgf_combo_add(w, luaL_checkstring(L, 2)) + 1);
        raise_pending(L);
        return 1;
    }
    if (strcmp(cls, "tabs") == 0)       /* tabs:add(title): the page, a column */
        return made(L, mgf_tabs_add(w, luaL_checkstring(L, 2)));
    return luaL_error(L, "mgf: a %s has no add methods", cls);
}

static int w_clear(lua_State *L)
{
    MgfWidget *w = checkw(L, 1);
    if (strcmp(class_of(w), "combobox") != 0)
        return luaL_error(L, "mgf: a %s has no clear", class_of(w));
    mgf_combo_clear(w);
    raise_pending(L);
    return 0;
}

static int w_count(lua_State *L)
{
    MgfWidget *w = checkw(L, 1);
    lua_pushinteger(L, strcmp(class_of(w), "combobox") == 0 ? mgf_combo_count(w) : 0);
    return 1;
}

static int w_message(lua_State *L)
{
    mgf_statusbar_message(checkw(L, 1), luaL_optstring(L, 2, ""));
    return 0;
}

/* ---- glview (meshview's own) ---- */

static MgfWidget *check_glview(lua_State *L, int i)
{
    MgfWidget *w = checkw(L, i);
    if (!glview_is(w))
        luaL_error(L, "mgf: a %s is not a glview", class_of(w));
    return w;
}

/* The function kept in the glview's own fields under key, pushed under its
   widget (fn, w), or nothing (0). */
static int push_glview_fn(lua_State *L, MgfWidget *w, const char *key)
{
    push_widget(L, w);
    lua_getiuservalue(L, -1, 1);
    if (lua_getfield(L, -1, key) != LUA_TFUNCTION) {
        lua_pop(L, 3);
        return 0;
    }
    lua_remove(L, -2);                  /* w fn */
    lua_insert(L, -2);                  /* fn w */
    return 1;
}

static void glview_draw(MgfWidget *w, int width, int height, void *data)
{
    (void)data;
    if (!ML || !push_glview_fn(ML, w, "__draw"))
        return;
    lua_pushinteger(ML, width);
    lua_pushinteger(ML, height);
    call(ML, 3, 0);
}

static const char *const ev_names[] = { "?", "press", "release", "move", "wheel", "enter",
                                        "leave", "key", "focus_in", "focus_out" };

/* An event as the input function gets it: { type = "press", x, y, button,
   left, right, middle, wheel, scancode, extended, pressed, char, shift,
   ctrl, alt }. Its result, true if it used the event. */
static int glview_input(MgfWidget *w, const MgfEvent *ev, void *data)
{
    (void)data;
    if (!ML || !push_glview_fn(ML, w, "__input"))
        return 0;
    lua_State *L = ML;
    lua_createtable(L, 0, 16);
    int t = ev->type >= 1 && ev->type <= 9 ? ev->type : 0;
    lua_pushstring(L, ev_names[t]);
    lua_setfield(L, -2, "type");
    lua_pushinteger(L, ev->x);
    lua_setfield(L, -2, "x");
    lua_pushinteger(L, ev->y);
    lua_setfield(L, -2, "y");
    lua_pushinteger(L, ev->button);
    lua_setfield(L, -2, "button");
    lua_pushboolean(L, ev->buttons & 1);
    lua_setfield(L, -2, "left");
    lua_pushboolean(L, ev->buttons & 2);
    lua_setfield(L, -2, "right");
    lua_pushboolean(L, ev->buttons & 4);
    lua_setfield(L, -2, "middle");
    lua_pushinteger(L, ev->wheel);
    lua_setfield(L, -2, "wheel");
    lua_pushboolean(L, ev->mods & MGF_MOD_SHIFT);
    lua_setfield(L, -2, "shift");
    lua_pushboolean(L, ev->mods & MGF_MOD_CTRL);
    lua_setfield(L, -2, "ctrl");
    lua_pushboolean(L, ev->mods & MGF_MOD_ALT);
    lua_setfield(L, -2, "alt");
    if (ev->type == MGF_EV_KEY) {
        lua_pushinteger(L, ev->scancode);
        lua_setfield(L, -2, "scancode");
        lua_pushboolean(L, ev->extended);
        lua_setfield(L, -2, "extended");
        lua_pushboolean(L, ev->pressed);
        lua_setfield(L, -2, "pressed");
        if (ev->text[0]) {
            lua_pushstring(L, ev->text);
            lua_setfield(L, -2, "char");
        }
    }
    if (call(L, 2, 1) < 0)
        return 1;
    int used = lua_toboolean(L, -1);
    lua_pop(L, 1);
    return used;
}

/* v:on_draw(fn): fn(v, width, height) draws the view with GL, its context
   current and its viewport not yet set. */
static int w_on_draw(lua_State *L)
{
    MgfWidget *w = check_glview(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    lua_getiuservalue(L, 1, 1);
    lua_pushvalue(L, 2);
    lua_setfield(L, -2, "__draw");
    glview_set_draw(w, glview_draw, NULL);
    return 0;
}

/* v:on_input(fn): fn(v, event), true if it used it (keys it does not use go
   on to the window's shortcuts and menus). */
static int w_on_input(lua_State *L)
{
    MgfWidget *w = check_glview(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    lua_getiuservalue(L, 1, 1);
    lua_pushvalue(L, 2);
    lua_setfield(L, -2, "__input");
    glview_set_input(w, glview_input, NULL);
    return 0;
}

/* v:label(x, y, text, 0xRRGGBB): text over the picture (axis names);
   v:clear_labels(). */
static int w_label_at(lua_State *L)
{
    MgfWidget *w = check_glview(L, 1);
    glview_add_label(w, (int)luaL_checkinteger(L, 2), (int)luaL_checkinteger(L, 3),
                     luaL_checkstring(L, 4), (uint32_t)luaL_optinteger(L, 5, 0xFFFFFF));
    return 0;
}

static int w_clear_labels(lua_State *L)
{
    glview_clear_labels(check_glview(L, 1));
    return 0;
}

/* v:savepng(path): the last picture as a PNG. true, or nil and why. */
static int w_savepng(lua_State *L)
{
    int rc = glview_save_png(check_glview(L, 1), luaL_checkstring(L, 2));
    if (rc < 0) {
        lua_pushnil(L);
        lua_pushstring(L, image_strerror(rc));
        return 2;
    }
    lua_pushboolean(L, 1);
    return 1;
}

/* ---- the widget metatable ---- */

static const luaL_Reg widget_methods[] = {
    { "on", w_on }, { "cancel", w_cancel }, { "shortcut", w_shortcut },
    { "vbox", w_vbox }, { "hbox", w_hbox }, { "form", w_form }, { "panel", w_panel },
    { "groupbox", w_groupbox }, { "label", w_label }, { "button", w_button },
    { "checkbox", w_checkbox }, { "combobox", w_combobox }, { "spinbox", w_spinbox },
    { "slider", w_slider }, { "separator", w_separator }, { "spacer", w_spacer },
    { "menubar", w_menubar }, { "statusbar", w_statusbar }, { "tabs", w_tabs },
    { "glview", w_glview },
    { "set_stretch", w_set_stretch }, { "set_spacing", w_set_spacing },
    { "set_margins", w_set_margins }, { "set_align", w_set_align },
    { "set_size_hint", w_set_size_hint }, { "row", w_row },
    { "alive", w_alive }, { "text", w_text }, { "set_text", w_set_text }, { "class", w_class },
    { "parent", w_parent }, { "window", w_window }, { "enabled", w_enabled },
    { "set_enabled", w_set_enabled }, { "visible", w_visible }, { "set_visible", w_set_visible },
    { "focus", w_focus }, { "focused", w_focused }, { "checked", w_checked },
    { "set_checked", w_set_checked }, { "value", w_value }, { "set_value", w_set_value },
    { "set_range", w_set_range }, { "geometry", w_geometry }, { "update", w_update },
    { "repaint", w_repaint }, { "destroy", w_destroy }, { "close", w_close },
    { "add", w_add }, { "clear", w_clear }, { "count", w_count }, { "message", w_message },
    { "on_draw", w_on_draw }, { "on_input", w_on_input }, { "label_at", w_label_at },
    { "clear_labels", w_clear_labels }, { "savepng", w_savepng },
    { NULL, NULL },
};

/* w.key: a method, else the program's own field */
static int w_index(lua_State *L)
{
    check_ud(L, 1);
    lua_pushvalue(L, 2);
    if (lua_rawget(L, lua_upvalueindex(1)) != LUA_TNIL)
        return 1;
    lua_getiuservalue(L, 1, 1);
    lua_pushvalue(L, 2);
    lua_rawget(L, -2);
    return 1;
}

static int w_newindex(lua_State *L)
{
    check_ud(L, 1);
    lua_getiuservalue(L, 1, 1);
    lua_pushvalue(L, 2);
    lua_pushvalue(L, 3);
    lua_rawset(L, -3);
    return 0;
}

static int w_tostring(lua_State *L)
{
    struct lwidget *u = check_ud(L, 1);
    if (!u->w)
        lua_pushliteral(L, "mgf widget (destroyed)");
    else
        lua_pushfstring(L, "mgf %s '%s'", class_of(u->w), mgf_text(u->w));
    return 1;
}

/* ---- menus ---- */

static void on_menu_item(MgfMenuItem *item, void *data)
{
    int ref = (int)(intptr_t)data;
    if (!ML)
        return;
    lua_rawgeti(ML, LUA_REGISTRYINDEX, ref);
    lua_pushstring(ML, mgf_menu_item_text(item));
    lua_pushboolean(ML, mgf_menu_item_checked(item));
    call(ML, 2, 0);
}

static int l_menu(lua_State *L)
{
    struct lmenu *m = lua_newuserdatauv(L, sizeof *m, 0);
    m->m = NULL;
    m->given = 0;
    luaL_setmetatable(L, MENU_MT);
    m->m = mgf_menu_new();
    if (!m->m)
        return luaL_error(L, "mgf: out of memory");
    return 1;
}

/* m:add(text, shortcut, fn [, { checkable, checked, enabled }]): the item;
   fn(text, checked) when it is chosen. */
static int m_add(lua_State *L)
{
    struct lmenu *m = check_menu(L, 1);
    const char *text = luaL_checkstring(L, 2);
    const char *keys = luaL_optstring(L, 3, NULL);
    luaL_checktype(L, 4, LUA_TFUNCTION);
    MgfKeyCombo k;
    if (keys && keys[0] && mgf_parse_shortcut(keys, &k) < 0)
        return luaL_error(L, "mgf: '%s' is not a shortcut", keys);
    lua_pushvalue(L, 4);
    int ref = luaL_ref(L, LUA_REGISTRYINDEX);  /* for as long as the menu is */
    MgfMenuItem *item = mgf_menu_add(m->m, text, keys && keys[0] ? keys : NULL, on_menu_item,
                                     (void *)(intptr_t)ref);
    if (!item) {
        luaL_unref(L, LUA_REGISTRYINDEX, ref);
        return luaL_error(L, "mgf: out of memory");
    }
    if (lua_istable(L, 5)) {
        if (lua_getfield(L, 5, "checkable") != LUA_TNIL)
            mgf_menu_item_set_checkable(item, lua_toboolean(L, -1));
        if (lua_getfield(L, 5, "checked") != LUA_TNIL)
            mgf_menu_item_set_checked(item, lua_toboolean(L, -1));
        if (lua_getfield(L, 5, "enabled") != LUA_TNIL)
            mgf_menu_item_set_enabled(item, lua_toboolean(L, -1));
        lua_pop(L, 3);
    }
    lua_pushlightuserdata(L, item);
    return 1;
}

static int m_add_separator(lua_State *L)
{
    mgf_menu_add_separator(check_menu(L, 1)->m);
    return 0;
}

static MgfMenuItem *check_item(lua_State *L, int i)
{
    luaL_checktype(L, i, LUA_TLIGHTUSERDATA);
    return lua_touserdata(L, i);
}

static int m_set_checked(lua_State *L)
{
    check_menu(L, 1);
    mgf_menu_item_set_checked(check_item(L, 2), lua_toboolean(L, 3));
    return 0;
}

static int m_set_enabled(lua_State *L)
{
    check_menu(L, 1);
    mgf_menu_item_set_enabled(check_item(L, 2), lua_toboolean(L, 3));
    return 0;
}

static int m_gc(lua_State *L)
{
    struct lmenu *m = check_menu(L, 1);
    if (m->m && !m->given)
        mgf_menu_free(m->m);
    m->m = NULL;
    return 0;
}

/* ---- the module's functions ---- */

static int l_window(lua_State *L)
{
    static const char *const kinds[] = { "plain", "resizable", "dialog", NULL };
    static const int flags[] = { 0, MGF_RESIZABLE, MGF_DIALOG };
    const char *title = luaL_checkstring(L, 1);
    int w = (int)luaL_checkinteger(L, 2), h = (int)luaL_checkinteger(L, 3);
    int f = flags[luaL_checkoption(L, 4, "plain", kinds)];
    MgfWidget *win = mgf_window(title, w, h, f);
    if (!win) {
        lua_pushnil(L);
        lua_pushliteral(L, "no window could be opened");
        return 2;
    }
    push_widget(L, win);
    return 1;
}

static int l_run(lua_State *L)
{
    int code = mgf_run();
    raise_pending(L);
    lua_pushinteger(L, code);
    return 1;
}

static int l_quit(lua_State *L)
{
    mgf_quit((int)luaL_optinteger(L, 1, 0));
    return 0;
}

static int l_process(lua_State *L)
{
    int done = mgf_process((int)luaL_optinteger(L, 1, 0));
    raise_pending(L);
    lua_pushboolean(L, done);
    return 1;
}

static void timer_free(struct ltimer *t)
{
    for (struct ltimer **p = &timers; *p; p = &(*p)->next)
        if (*p == t) {
            *p = t->next;
            break;
        }
    if (ML)
        luaL_unref(ML, LUA_REGISTRYINDEX, t->ref);
    free(t);
}

static void on_timer(void *data)
{
    struct ltimer *t = data;
    if (!ML)
        return;
    int id = t->id;
    lua_rawgeti(ML, LUA_REGISTRYINDEX, t->ref);
    if (!t->repeat)
        timer_free(t);                  /* done: fn may start another */
    lua_pushinteger(ML, id);
    call(ML, 1, 0);
}

/* mgf.timer(ms, fn [, repeat]): fn(id) after ms, again every ms if repeat */
static int l_timer(lua_State *L)
{
    int ms = (int)luaL_checkinteger(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    struct ltimer *t = malloc(sizeof *t);
    if (!t)
        return luaL_error(L, "mgf: out of memory");
    lua_pushvalue(L, 2);
    t->ref = luaL_ref(L, LUA_REGISTRYINDEX);
    t->repeat = lua_toboolean(L, 3);
    t->next = timers;
    timers = t;
    t->id = mgf_timer(ms > 0 ? ms : 1, t->repeat, on_timer, t);
    lua_pushinteger(L, t->id);
    return 1;
}

static int l_timer_stop(lua_State *L)
{
    int id = (int)luaL_checkinteger(L, 1);
    for (struct ltimer *t = timers; t; t = t->next)
        if (t->id == id) {
            mgf_timer_stop(id);
            timer_free(t);
            break;
        }
    return 0;
}

static MgfWidget *opt_window(lua_State *L, int i)
{
    return lua_isnoneornil(L, i) ? NULL : checkw(L, i);
}

/* mgf.message(win, level, buttons, text): true for OK / Yes */
static int l_message(lua_State *L)
{
    MgfWidget *w = opt_window(L, 1);
    const char *level = luaL_checkstring(L, 2), *buttons = luaL_checkstring(L, 3);
    lua_pushboolean(L, mgf_message(w, level, buttons, luaL_checkstring(L, 4)) == 0);
    return 1;
}

static int file_dialog(lua_State *L, int save)
{
    MgfWidget *w = opt_window(L, 1);
    const char *filter = luaL_optstring(L, 2, "*"), *dir = luaL_optstring(L, 3, NULL);
    char out[1024];
    int rc = save ? mgf_save_file(w, filter, dir, out, sizeof out)
                  : mgf_open_file(w, filter, dir, out, sizeof out);
    if (rc == 0)
        lua_pushstring(L, out);
    else
        lua_pushnil(L);
    return 1;
}

static int l_open_file(lua_State *L) { return file_dialog(L, 0); }
static int l_save_file(lua_State *L) { return file_dialog(L, 1); }

static int l_text_width(lua_State *L)
{
    lua_pushinteger(L, mgf_text_width(luaL_checkstring(L, 1)));
    return 1;
}

static int l_text_height(lua_State *L)
{
    lua_pushinteger(L, mgf_text_height());
    return 1;
}

/* At lua_close: MGF may still destroy widgets after, with no Lua to tell. */
static int closing(lua_State *L)
{
    (void)L;
    ML = NULL;
    return 0;
}

int luaopen_mgf(lua_State *L)
{
    lua_rawgeti(L, LUA_REGISTRYINDEX, LUA_RIDX_MAINTHREAD);
    ML = lua_tothread(L, -1);
    lua_pop(L, 1);
    lua_newtable(L);
    widgets_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_newuserdatauv(L, 1, 0);         /* gone at lua_close: ML with it */
    lua_createtable(L, 0, 1);
    lua_pushcfunction(L, closing);
    lua_setfield(L, -2, "__gc");
    lua_setmetatable(L, -2);
    luaL_ref(L, LUA_REGISTRYINDEX);

    luaL_newmetatable(L, WIDGET_MT);
    luaL_newlib(L, widget_methods);
    lua_pushcclosure(L, w_index, 1);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, w_newindex);
    lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, w_tostring);
    lua_setfield(L, -2, "__tostring");
    lua_pop(L, 1);

    static const luaL_Reg menu_methods[] = {
        { "add", m_add }, { "add_separator", m_add_separator }, { "set_checked", m_set_checked },
        { "set_enabled", m_set_enabled }, { NULL, NULL },
    };
    luaL_newmetatable(L, MENU_MT);
    luaL_newlib(L, menu_methods);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, m_gc);
    lua_setfield(L, -2, "__gc");
    lua_pop(L, 1);

    static const luaL_Reg funcs[] = {
        { "window", l_window }, { "run", l_run }, { "quit", l_quit }, { "process", l_process },
        { "timer", l_timer }, { "timer_stop", l_timer_stop }, { "menu", l_menu },
        { "message", l_message }, { "open_file", l_open_file }, { "save_file", l_save_file },
        { "text_width", l_text_width }, { "text_height", l_text_height }, { NULL, NULL },
    };
    luaL_newlib(L, funcs);
    lua_pushliteral(L, "1.0 (meshview's subset)");
    lua_setfield(L, -2, "_VERSION");
    return 1;
}
