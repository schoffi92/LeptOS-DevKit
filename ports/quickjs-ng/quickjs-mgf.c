/*
 * quickjs-mgf.c - LeptOS's MGF widgets for QuickJS-ng: the "qjs:mgf" module.
 *
 *   import * as mgf from "qjs:mgf";
 *   const win = mgf.window("Hello", 320, 160);
 *   const col = win.vbox();
 *   const name = col.lineedit("").setPlaceholder("Your name");
 *   col.button("&Greet").on("clicked", () =>
 *       mgf.message(win, "info", "ok", "Hello, " + name.text()));
 *   mgf.run();
 *
 * The same shape as Lua's mgf module (lua/lua_api.md), in JavaScript's
 * ways: camelCase names, indexes from 0, null for none. mgf.md is the
 * guide.
 *
 * How it holds things:
 *   - A widget's JS object lives as long as the widget: this file keeps a
 *     reference from the widget to it (the table `widgets`), so the same
 *     object always comes back and fields set on it stay. When the widget is
 *     destroyed the reference goes, the object is dead (alive() false) and
 *     its methods throw. MGF's own user pointer is left alone.
 *   - The functions MGF calls (signals, shortcuts, timers, menus, a virtual
 *     list's cells, a form's handlers) are kept by what they belong to and
 *     freed with it: a widget's when it is destroyed, a timer's when it
 *     ends.
 *   - An exception in one of them is kept, the running loop (mgf.run,
 *     mgf.process, a dialog's run) is stopped, and the loop's call throws
 *     it. Promise jobs run after each call, so async handlers work.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mgf.h>

#include "quickjs.h"
#include "quickjs-mgf.h"

#define countof(a) (sizeof(a) / sizeof((a)[0]))

/* ---- A table of pointers ---------------------------------------------- */

typedef struct MapEnt {
    struct MapEnt *next;
    const void *key;
    void *val;
} MapEnt;

typedef struct {
    MapEnt **b;
    size_t nb, n;
} PtrMap;

static size_t map_hash(const void *p, size_t nb)
{
    uintptr_t x = (uintptr_t)p;
    x ^= x >> 17;
    x *= 0x9E3779B97F4A7C15ull;
    return (size_t)(x >> 29) & (nb - 1);
}

static void *map_get(PtrMap *m, const void *key)
{
    MapEnt *e;
    if (!m->nb)
        return NULL;
    for (e = m->b[map_hash(key, m->nb)]; e; e = e->next)
        if (e->key == key)
            return e->val;
    return NULL;
}

static int map_put(PtrMap *m, const void *key, void *val)
{
    MapEnt *e;
    size_t h;
    if (m->n >= m->nb) {
        size_t nb = m->nb ? m->nb * 2 : 64, i;
        MapEnt **b = calloc(nb, sizeof(*b));
        if (!b)
            return -1;
        for (i = 0; i < m->nb; i++) {
            while ((e = m->b[i])) {
                m->b[i] = e->next;
                h = map_hash(e->key, nb);
                e->next = b[h];
                b[h] = e;
            }
        }
        free(m->b);
        m->b = b;
        m->nb = nb;
    }
    e = malloc(sizeof(*e));
    if (!e)
        return -1;
    h = map_hash(key, m->nb);
    e->key = key;
    e->val = val;
    e->next = m->b[h];
    m->b[h] = e;
    m->n++;
    return 0;
}

static void map_del(PtrMap *m, const void *key)
{
    MapEnt **pe, *e;
    if (!m->nb)
        return;
    for (pe = &m->b[map_hash(key, m->nb)]; (e = *pe); pe = &e->next) {
        if (e->key == key) {
            *pe = e->next;
            free(e);
            m->n--;
            return;
        }
    }
}

/* ---- What is kept ------------------------------------------------------ */

typedef struct JsWidget JsWidget;

/* A JS function MGF calls: a signal's listener or a window's shortcut. */
typedef struct Handler {
    struct Handler *next;
    JsWidget *owner;
    int signal;                 /* MGF_*; -1: a shortcut */
    JSValue fn;
} Handler;

/* A value kept while a widget lives: a menu given to its menu bar, ... */
typedef struct Keep {
    struct Keep *next;
    JSValue v;
} Keep;

/* Memory kept while a widget lives: icons (MGF keeps the program's). */
typedef struct Blob {
    struct Blob *next;
    uint8_t data[];
} Blob;

/* The functions of one mgf_ui_connect: handler i of the table is fns[i]. */
#define UI_TRAMPS 64
typedef struct UiConn {
    struct UiConn *next;
    int n;
    MgfUiHandler table[UI_TRAMPS + 1];
    JSValue fns[UI_TRAMPS];
} UiConn;

struct JsWidget {
    MgfWidget *w;               /* NULL once destroyed */
    JSValue obj;                /* held while w lives; then JS_UNDEFINED */
    Handler *handlers;
    Keep *keep;
    Blob *blobs;
    UiConn *conns;
    JSValue vcell;              /* a virtual list's cell function */
    char *vcell_text;           /* its last answer, as MGF wants it kept */
};

/* A tree item's JS object: kept while the item lives, as a widget's. */
typedef struct {
    MgfTreeItem *it;            /* NULL once removed */
    JsWidget *tree;
    JSValue obj;
} JsTreeItem;

typedef struct MenuEntry {
    struct MenuEntry *next;
    JSValue fn;
    JSValue item;               /* its MenuItem object */
    MgfMenuItem *mi;
} MenuEntry;

typedef struct JsMenu {
    MgfMenu *m;                 /* NULL once freed (with what it was given to) */
    int owned;                  /* given to a menu bar or a submenu item */
    MenuEntry *entries;
    Keep *keep;                 /* its submenus */
} JsMenu;

typedef struct {
    MgfMenuItem *mi;
    JSValue menu;               /* the Menu it is in (kept alive by it) */
} JsMenuItem;

typedef struct {
    MgfUi *ui;
    JSValue root;               /* the form's root widget: alive = the form */
} JsUi;

typedef struct Timer {
    struct Timer *next;
    int id;
    int repeat;
    JSValue fn;
} Timer;

static struct {
    JSContext *ctx;
    JSClassID widget_class, menu_class, menuitem_class, item_class, ui_class;
    PtrMap widgets;             /* MgfWidget * -> JsWidget * */
    PtrMap items;               /* MgfTreeItem * -> JsTreeItem * */
    JSValue pending;            /* a handler's exception; JS_UNINITIALIZED: none */
    /* The loops under way, innermost last: a dialog's run (the dialog), or
       mgf.run / mgf.process (NULL). */
    MgfWidget *loops[32];
    int nloops;
    Timer *timers;
    int inited;
} S;

/* ---- Exceptions from handlers ------------------------------------------ */

static void keep_exception(JSContext *ctx, JSValue e)
{
    if (JS_IsUninitialized(S.pending))
        S.pending = e;
    else
        JS_FreeValue(ctx, e);
}

static void drain_jobs(void)
{
    JSContext *c;
    int r;
    for (;;) {
        r = JS_ExecutePendingJob(JS_GetRuntime(S.ctx), &c);
        if (r <= 0) {
            if (r < 0)
                keep_exception(c, JS_GetException(c));
            break;
        }
    }
}

/* An async handler's promise rejected: that is the handler's exception. */
static JSValue js_on_reject(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    keep_exception(ctx, JS_DupValue(ctx, argc > 0 ? argv[0] : JS_UNDEFINED));
    return JS_UNDEFINED;
}

/* After calling JS from MGF: keep an exception (or watch the promise an
   async handler gave), run the promise jobs, and if an exception is kept,
   end the innermost loop, so that its call throws it. A later rejection
   ends the loop that runs then. */
static void after_call(JSValue r)
{
    JSContext *ctx = S.ctx;
    if (JS_IsException(r)) {
        keep_exception(ctx, JS_GetException(ctx));
    } else {
        if (JS_IsPromise(r)) {
            JSValue on = JS_NewCFunction(ctx, js_on_reject, "onReject", 1);
            JSValue fn = JS_GetPropertyStr(ctx, r, "catch");
            JSValue p = JS_Call(ctx, fn, r, 1, (JSValueConst *)&on);
            if (JS_IsException(p))
                keep_exception(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, p);
            JS_FreeValue(ctx, fn);
            JS_FreeValue(ctx, on);
        }
        JS_FreeValue(ctx, r);
    }
    drain_jobs();
    if (!JS_IsUninitialized(S.pending) && S.nloops > 0) {
        MgfWidget *top = S.loops[S.nloops - 1];
        if (top)
            mgf_dialog_done(top, 0);
        else
            mgf_quit(1);
    }
}

static int loop_enter(JSContext *ctx, MgfWidget *dialog)
{
    if (S.nloops == (int)countof(S.loops)) {
        JS_ThrowRangeError(ctx, "too many loops, one in another");
        return -1;
    }
    S.loops[S.nloops++] = dialog;
    return 0;
}

static void loop_leave(void)
{
    S.nloops--;
}

/* A binding's result: the kept exception instead, if a handler it set off
   threw (a handler of the caller's may catch it). */
static JSValue check(JSContext *ctx, JSValue v)
{
    if (!JS_IsUninitialized(S.pending)) {
        JSValue e = S.pending;
        S.pending = JS_UNINITIALIZED;
        JS_FreeValue(ctx, v);
        return JS_Throw(ctx, e);
    }
    return v;
}

static int busy(void)
{
    return !JS_IsUninitialized(S.pending);   /* failing: call nothing more */
}

/* ---- Widgets as values ------------------------------------------------- */

static void on_destroyed(MgfWidget *w, void *data);
static void items_kill(JsWidget *tree, MgfTreeItem *only);
static void menu_kill(JSContext *ctx, JsMenu *jm);

static JSValue widget_value(JSContext *ctx, MgfWidget *w)
{
    JsWidget *jw;
    JSValue obj;

    if (!w)
        return JS_NULL;
    jw = map_get(&S.widgets, w);
    if (jw)
        return JS_DupValue(ctx, jw->obj);
    jw = calloc(1, sizeof(*jw));
    if (!jw)
        return JS_ThrowOutOfMemory(ctx);
    obj = JS_NewObjectClass(ctx, S.widget_class);
    if (JS_IsException(obj)) {
        free(jw);
        return obj;
    }
    if (map_put(&S.widgets, w, jw) < 0) {
        free(jw);
        JS_FreeValue(ctx, obj);
        return JS_ThrowOutOfMemory(ctx);
    }
    jw->w = w;
    jw->vcell = JS_UNDEFINED;
    jw->obj = JS_DupValue(ctx, obj);
    JS_SetOpaque(obj, jw);
    mgf_on(w, MGF_DESTROYED, on_destroyed, jw);
    return obj;
}

static void free_handlers(JSContext *ctx, JsWidget *jw)
{
    Handler *h;
    UiConn *c;
    Blob *b;
    Keep *k;
    int i;

    while ((h = jw->handlers)) {
        jw->handlers = h->next;
        JS_FreeValue(ctx, h->fn);
        free(h);
    }
    while ((c = jw->conns)) {
        jw->conns = c->next;
        for (i = 0; i < c->n; i++) {
            JS_FreeValue(ctx, c->fns[i]);
            free((char *)c->table[i].name);
        }
        free(c);
    }
    while ((k = jw->keep)) {
        JsMenu *jm = JS_GetOpaque(k->v, S.menu_class);
        jw->keep = k->next;
        if (jm && jm->owned)
            menu_kill(ctx, jm);     /* a menu bar's: freed by MGF with it */
        JS_FreeValue(ctx, k->v);
        free(k);
    }
    while ((b = jw->blobs)) {
        jw->blobs = b->next;
        free(b);
    }
    JS_FreeValue(ctx, jw->vcell);
    jw->vcell = JS_UNDEFINED;
    free(jw->vcell_text);
    jw->vcell_text = NULL;
}

/* MGF_DESTROYED: always the widget's last listener (on() keeps it so). */
static void on_destroyed(MgfWidget *w, void *data)
{
    JSContext *ctx = S.ctx;
    JsWidget *jw = data;
    JSValue obj;

    map_del(&S.widgets, w);
    items_kill(jw, NULL);
    free_handlers(ctx, jw);
    jw->w = NULL;
    obj = jw->obj;
    jw->obj = JS_UNDEFINED;
    JS_FreeValue(ctx, obj);         /* may free jw: the last thing */
}

static void widget_finalizer(JSRuntime *rt, JSValue val)
{
    JsWidget *jw = JS_GetOpaque(val, S.widget_class);
    if (!jw)
        return;
    if (jw->w) {                    /* only as the runtime goes */
        map_del(&S.widgets, jw->w);
        mgf_off(jw->w, MGF_DESTROYED, on_destroyed, jw);
        jw->w = NULL;
    }
    free(jw);
}

static void widget_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    JsWidget *jw = JS_GetOpaque(val, S.widget_class);
    Handler *h;
    UiConn *c;
    Keep *k;
    int i;
    if (!jw)
        return;
    for (h = jw->handlers; h; h = h->next)
        JS_MarkValue(rt, h->fn, mark);
    for (c = jw->conns; c; c = c->next)
        for (i = 0; i < c->n; i++)
            JS_MarkValue(rt, c->fns[i], mark);
    for (k = jw->keep; k; k = k->next)
        JS_MarkValue(rt, k->v, mark);
    JS_MarkValue(rt, jw->vcell, mark);
}

static int keep_value(JsWidget *jw, JSContext *ctx, JSValueConst v)
{
    Keep *k = malloc(sizeof(*k));
    if (!k) {
        JS_ThrowOutOfMemory(ctx);
        return -1;
    }
    k->v = JS_DupValue(ctx, v);
    k->next = jw->keep;
    jw->keep = k;
    return 0;
}

/* A widget argument; NULL allowed (null or undefined) if nullable. */
static int get_widget(JSContext *ctx, JSValueConst v, MgfWidget **out, int nullable)
{
    JsWidget *jw;
    if (nullable && (JS_IsNull(v) || JS_IsUndefined(v))) {
        *out = NULL;
        return 0;
    }
    jw = JS_GetOpaque2(ctx, v, S.widget_class);
    if (!jw)
        return -1;
    if (!jw->w) {
        JS_ThrowTypeError(ctx, "the widget is destroyed");
        return -1;
    }
    *out = jw->w;
    return 0;
}

static const char *class_of(MgfWidget *w)
{
    const MgfClass *c = mgf_class(w);
    return c && c->name ? c->name : "";
}

/* ---- Arguments ---------------------------------------------------------- */

typedef struct {
    JSContext *ctx;
    const char *s[8];
    int n;
} Strs;

/* A string argument, freed by strs_free; NULL (exception) if it is none.
   undefined gives def, if def is not NULL; null gives NULL in *out when
   nullable. */
static int str_arg(Strs *st, int argc, JSValueConst *argv, int i, const char *def,
                   int nullable, const char **out)
{
    const char *s;
    if (i >= argc || JS_IsUndefined(argv[i])) {
        if (def || nullable) {
            *out = def;
            return 0;
        }
        JS_ThrowTypeError(st->ctx, "argument %d: a string is needed", i + 1);
        return -1;
    }
    if (nullable && JS_IsNull(argv[i])) {
        *out = NULL;
        return 0;
    }
    if (st->n >= (int)countof(st->s)) {
        JS_ThrowInternalError(st->ctx, "too many strings");
        return -1;
    }
    s = JS_ToCString(st->ctx, argv[i]);
    if (!s)
        return -1;
    st->s[st->n++] = s;
    *out = s;
    return 0;
}

static void strs_free(Strs *st)
{
    while (st->n > 0)
        JS_FreeCString(st->ctx, st->s[--st->n]);
}

static int int_arg(JSContext *ctx, int argc, JSValueConst *argv, int i, int def, int *out)
{
    if (i >= argc || JS_IsUndefined(argv[i])) {
        *out = def;
        return 0;
    }
    if (JS_IsBool(argv[i])) {
        *out = JS_ToBool(ctx, argv[i]);
        return 0;
    }
    return JS_ToInt32(ctx, out, argv[i]);
}

static int bool_arg(JSContext *ctx, int argc, JSValueConst *argv, int i, int def)
{
    if (i >= argc || JS_IsUndefined(argv[i]))
        return def;
    return JS_ToBool(ctx, argv[i]);
}

static int fn_arg(JSContext *ctx, int argc, JSValueConst *argv, int i)
{
    if (i >= argc || !JS_IsFunction(ctx, argv[i])) {
        JS_ThrowTypeError(ctx, "argument %d: a function is needed", i + 1);
        return -1;
    }
    return 0;
}

/* RGBA pixels (an ArrayBuffer or a typed array of width*height*4 bytes),
   copied into memory the widget keeps. */
static const uint8_t *rgba_arg(JSContext *ctx, JsWidget *jw, JSValueConst v, int width,
                               int height)
{
    size_t size, need;
    uint8_t *p;
    Blob *b;
    if (width <= 0 || height <= 0 || width > 4096 || height > 4096) {
        JS_ThrowRangeError(ctx, "an icon's size is 1 to 4096 pixels a side");
        return NULL;
    }
    need = (size_t)width * height * 4;
    p = JS_GetUint8Array(ctx, &size, v);
    if (!p) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        p = JS_GetArrayBuffer(ctx, &size, v);
    }
    if (!p) {
        size_t off, len, bpe;
        JSValue ab;
        JS_FreeValue(ctx, JS_GetException(ctx));
        ab = JS_GetTypedArrayBuffer(ctx, v, &off, &len, &bpe);
        if (JS_IsException(ab))
            return NULL;
        p = JS_GetArrayBuffer(ctx, &size, ab);
        JS_FreeValue(ctx, ab);
        if (!p)
            return NULL;
        p += off;
        size = len;
    }
    if (size < need) {
        JS_ThrowRangeError(ctx, "the icon needs %zu bytes (width*height*4), not %zu", need, size);
        return NULL;
    }
    b = malloc(sizeof(*b) + need);
    if (!b) {
        JS_ThrowOutOfMemory(ctx);
        return NULL;
    }
    memcpy(b->data, p, need);
    b->next = jw->blobs;
    jw->blobs = b;
    return b->data;
}

static JSValue xy_value(JSContext *ctx, int x, int y)
{
    JSValue o = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, o, "x", JS_NewInt32(ctx, x));
    JS_SetPropertyStr(ctx, o, "y", JS_NewInt32(ctx, y));
    return o;
}

static JSValue rect_value(JSContext *ctx, MgfRect r)
{
    JSValue o = xy_value(ctx, r.x, r.y);
    JS_SetPropertyStr(ctx, o, "width", JS_NewInt32(ctx, r.w));
    JS_SetPropertyStr(ctx, o, "height", JS_NewInt32(ctx, r.h));
    return o;
}

/* ---- Signals ----------------------------------------------------------- */

static const struct { const char *name; int signal; } signal_names[] = {
    { "clicked", MGF_CLICKED },     { "changed", MGF_CHANGED },
    { "activated", MGF_ACTIVATED }, { "close", MGF_CLOSE },
    { "resized", MGF_RESIZED },     { "focusIn", MGF_FOCUS_IN },
    { "focus_in", MGF_FOCUS_IN },   { "focusOut", MGF_FOCUS_OUT },
    { "focus_out", MGF_FOCUS_OUT }, { "destroyed", MGF_DESTROYED },
    { "sorted", MGF_SORTED },       { "expanding", MGF_EXPANDING },
    { "context", MGF_CONTEXT },
};

/* A signal: its name, Qt's name for it ("toggled", "valueChanged"...), or
   a number (a program's own: from MGF_SIGNAL_USER, 100). */
static int signal_arg(JSContext *ctx, JSValueConst v, int *out)
{
    const char *s;
    size_t len, i;
    int sig;
    if (JS_IsNumber(v))
        return JS_ToInt32(ctx, out, v);
    s = JS_ToCStringLen(ctx, &len, v);
    if (!s)
        return -1;
    sig = -1;
    for (i = 0; i < countof(signal_names); i++)
        if (!strcmp(s, signal_names[i].name))
            sig = signal_names[i].signal;
    if (sig < 0)
        sig = mgf_ui_signal(s, len);
    if (sig < 0) {
        JS_ThrowTypeError(ctx, "no such signal: %s", s);
        JS_FreeCString(ctx, s);
        return -1;
    }
    JS_FreeCString(ctx, s);
    *out = sig;
    return 0;
}

/* A listener: fn(widget), with this the widget it listens on. */
static void on_signal(MgfWidget *w, void *data)
{
    JSContext *ctx = S.ctx;
    Handler *h = data;
    JSValue fn, self, arg, r;

    if (busy() || !h->owner->w)
        return;
    fn = JS_DupValue(ctx, h->fn);           /* the handler may remove itself */
    self = JS_DupValue(ctx, h->owner->obj);
    arg = widget_value(ctx, w);
    if (JS_IsException(arg)) {
        r = arg;
    } else {
        r = JS_Call(ctx, fn, self, 1, (JSValueConst *)&arg);
        JS_FreeValue(ctx, arg);
    }
    JS_FreeValue(ctx, self);
    JS_FreeValue(ctx, fn);
    after_call(r);
}

static Handler *handler_new(JSContext *ctx, JsWidget *jw, int signal, JSValueConst fn)
{
    Handler *h = malloc(sizeof(*h));
    if (!h) {
        JS_ThrowOutOfMemory(ctx);
        return NULL;
    }
    h->owner = jw;
    h->signal = signal;
    h->fn = JS_DupValue(ctx, fn);
    h->next = jw->handlers;
    jw->handlers = h;
    return h;
}

static int widget_on(JSContext *ctx, JsWidget *jw, int signal, JSValueConst fn)
{
    Handler *h = handler_new(ctx, jw, signal, fn);
    if (!h)
        return -1;
    mgf_on(jw->w, signal, on_signal, h);
    if (signal == MGF_DESTROYED) {
        /* ours stays last: it frees what the others need */
        mgf_off(jw->w, MGF_DESTROYED, on_destroyed, jw);
        mgf_on(jw->w, MGF_DESTROYED, on_destroyed, jw);
    }
    return 0;
}

/* Remove fn's listener of signal, or every listener of it (fn undefined). */
static void widget_off(JSContext *ctx, JsWidget *jw, int signal, JSValueConst fn)
{
    Handler **ph = &jw->handlers, *h;
    while ((h = *ph)) {
        if (h->signal == signal && (JS_IsUndefined(fn) || JS_IsStrictEqual(ctx, h->fn, fn))) {
            mgf_off(jw->w, signal, on_signal, h);
            *ph = h->next;
            JS_FreeValue(ctx, h->fn);   /* on_signal holds its own while calling */
            free(h);
            if (!JS_IsUndefined(fn))
                return;
            continue;
        }
        ph = &h->next;
    }
}

/* ---- Tree items --------------------------------------------------------- */

static JSValue item_value(JSContext *ctx, JsWidget *tree, MgfTreeItem *it)
{
    JsTreeItem *ji;
    JSValue obj;
    if (!it)
        return JS_NULL;
    ji = map_get(&S.items, it);
    if (ji)
        return JS_DupValue(ctx, ji->obj);
    ji = calloc(1, sizeof(*ji));
    if (!ji)
        return JS_ThrowOutOfMemory(ctx);
    obj = JS_NewObjectClass(ctx, S.item_class);
    if (JS_IsException(obj)) {
        free(ji);
        return obj;
    }
    if (map_put(&S.items, it, ji) < 0) {
        free(ji);
        JS_FreeValue(ctx, obj);
        return JS_ThrowOutOfMemory(ctx);
    }
    ji->it = it;
    ji->tree = tree;
    ji->obj = JS_DupValue(ctx, obj);
    JS_SetOpaque(obj, ji);
    return obj;
}

static void item_kill(JsTreeItem *ji)
{
    JSValue obj = ji->obj;
    map_del(&S.items, ji->it);
    ji->it = NULL;
    ji->obj = JS_UNDEFINED;
    JS_FreeValue(S.ctx, obj);           /* may free ji */
}

/* The items of `tree` going: `only` and the items under it, or all of the
   tree's (only NULL). */
static void items_kill_under(JsWidget *tree, MgfTreeItem *it)
{
    MgfTreeItem *c, *next;
    JsTreeItem *ji;
    for (c = mgf_tree_first_child(tree->w, it); c; c = next) {
        next = mgf_tree_next_sibling(c);
        items_kill_under(tree, c);
    }
    ji = map_get(&S.items, it);
    if (ji)
        item_kill(ji);
}

static void items_kill(JsWidget *tree, MgfTreeItem *only)
{
    size_t i;
    MapEnt *e, *next;
    if (only) {
        items_kill_under(tree, only);
        return;
    }
    for (i = 0; i < S.items.nb; i++) {
        for (e = S.items.b[i]; e; e = next) {
            JsTreeItem *ji = e->val;
            next = e->next;
            if (ji->tree == tree)
                item_kill(ji);          /* deletes e */
        }
    }
}

static void item_finalizer(JSRuntime *rt, JSValue val)
{
    JsTreeItem *ji = JS_GetOpaque(val, S.item_class);
    if (!ji)
        return;
    if (ji->it)
        map_del(&S.items, ji->it);
    free(ji);
}

static int get_item(JSContext *ctx, JSValueConst v, JsWidget *tree, MgfTreeItem **out,
                    int nullable)
{
    JsTreeItem *ji;
    if (nullable && (JS_IsNull(v) || JS_IsUndefined(v))) {
        *out = NULL;
        return 0;
    }
    ji = JS_GetOpaque2(ctx, v, S.item_class);
    if (!ji)
        return -1;
    if (!ji->it) {
        JS_ThrowTypeError(ctx, "the tree item is removed");
        return -1;
    }
    if (ji->tree != tree) {
        JS_ThrowTypeError(ctx, "the item is in another tree");
        return -1;
    }
    *out = ji->it;
    return 0;
}

/* ---- Menus -------------------------------------------------------------- */

static void menu_kill(JSContext *ctx, JsMenu *jm)
{
    Keep *k;
    jm->m = NULL;
    for (k = jm->keep; k; k = k->next) {
        JsMenu *sub = JS_GetOpaque(k->v, S.menu_class);
        if (sub)
            menu_kill(ctx, sub);        /* freed with it */
    }
}

static void menu_finalizer(JSRuntime *rt, JSValue val)
{
    JsMenu *jm = JS_GetOpaque(val, S.menu_class);
    MenuEntry *e;
    Keep *k;
    if (!jm)
        return;
    if (jm->m && !jm->owned)
        mgf_menu_free(jm->m);
    while ((e = jm->entries)) {
        jm->entries = e->next;
        JS_FreeValueRT(rt, e->fn);
        JS_FreeValueRT(rt, e->item);
        free(e);
    }
    while ((k = jm->keep)) {
        jm->keep = k->next;
        JS_FreeValueRT(rt, k->v);
        free(k);
    }
    free(jm);
}

static void menu_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    JsMenu *jm = JS_GetOpaque(val, S.menu_class);
    MenuEntry *e;
    Keep *k;
    if (!jm)
        return;
    for (e = jm->entries; e; e = e->next) {
        JS_MarkValue(rt, e->fn, mark);
        JS_MarkValue(rt, e->item, mark);
    }
    for (k = jm->keep; k; k = k->next)
        JS_MarkValue(rt, k->v, mark);
}

static void menuitem_finalizer(JSRuntime *rt, JSValue val)
{
    JsMenuItem *ji = JS_GetOpaque(val, S.menuitem_class);
    if (!ji)
        return;
    JS_FreeValueRT(rt, ji->menu);
    free(ji);
}

static void menuitem_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    JsMenuItem *ji = JS_GetOpaque(val, S.menuitem_class);
    if (ji)
        JS_MarkValue(rt, ji->menu, mark);
}

static JsMenu *get_menu(JSContext *ctx, JSValueConst v)
{
    JsMenu *jm = JS_GetOpaque2(ctx, v, S.menu_class);
    if (!jm)
        return NULL;
    if (!jm->m) {
        JS_ThrowTypeError(ctx, "the menu is freed (with the window it was in)");
        return NULL;
    }
    return jm;
}

/* An item chosen: fn(text, checked, item). */
static void on_menu(MgfMenuItem *mi, void *data)
{
    JSContext *ctx = S.ctx;
    MenuEntry *e = data;
    JSValue fn, item, args[3], r;
    const char *t;
    if (busy())
        return;
    fn = JS_DupValue(ctx, e->fn);
    item = JS_DupValue(ctx, e->item);
    t = mgf_menu_item_text(mi);
    args[0] = JS_NewString(ctx, t ? t : "");
    args[1] = JS_NewBool(ctx, mgf_menu_item_checked(mi));
    args[2] = item;
    r = JS_Call(ctx, fn, JS_UNDEFINED, 3, (JSValueConst *)args);
    JS_FreeValue(ctx, args[0]);
    JS_FreeValue(ctx, item);
    JS_FreeValue(ctx, fn);
    after_call(r);
}

/* ---- Forms: one trampoline for each handler of a connect ---------------- */

static void ui_call(MgfWidget *w, void *data, int i)
{
    JSContext *ctx = S.ctx;
    UiConn *c = data;
    JSValue fn, arg, r;
    if (busy())
        return;
    fn = JS_DupValue(ctx, c->fns[i]);
    arg = widget_value(ctx, w);
    if (JS_IsException(arg)) {
        r = arg;
    } else {
        r = JS_Call(ctx, fn, arg, 1, (JSValueConst *)&arg);
        JS_FreeValue(ctx, arg);
    }
    JS_FreeValue(ctx, fn);
    after_call(r);
}

#define UI_T(i) static void ui_t##i(MgfWidget *w, void *d) { ui_call(w, d, i); }
#define UI_T8(b) UI_T(b##0) UI_T(b##1) UI_T(b##2) UI_T(b##3) \
                 UI_T(b##4) UI_T(b##5) UI_T(b##6) UI_T(b##7)
UI_T8(0) UI_T8(1) UI_T8(2) UI_T8(3) UI_T8(4) UI_T8(5) UI_T8(6) UI_T8(7)
#define UI_N(i) ui_t##i,
#define UI_N8(b) UI_N(b##0) UI_N(b##1) UI_N(b##2) UI_N(b##3) \
                 UI_N(b##4) UI_N(b##5) UI_N(b##6) UI_N(b##7)
static const MgfHandler ui_tramps[UI_TRAMPS] = {
    UI_N8(0) UI_N8(1) UI_N8(2) UI_N8(3) UI_N8(4) UI_N8(5) UI_N8(6) UI_N8(7)
};

static void ui_finalizer(JSRuntime *rt, JSValue val)
{
    JsUi *ju = JS_GetOpaque(val, S.ui_class);
    if (!ju)
        return;
    JS_FreeValueRT(rt, ju->root);
    free(ju);
}

static void ui_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    JsUi *ju = JS_GetOpaque(val, S.ui_class);
    if (ju)
        JS_MarkValue(rt, ju->root, mark);
}

static JSValue ui_value(JSContext *ctx, MgfUi *ui)
{
    JsUi *ju;
    JSValue obj, root;
    root = widget_value(ctx, mgf_ui_root(ui));
    if (JS_IsException(root))
        return root;
    ju = calloc(1, sizeof(*ju));
    if (!ju) {
        JS_FreeValue(ctx, root);
        return JS_ThrowOutOfMemory(ctx);
    }
    obj = JS_NewObjectClass(ctx, S.ui_class);
    if (JS_IsException(obj)) {
        JS_FreeValue(ctx, root);
        free(ju);
        return obj;
    }
    ju->ui = ui;
    ju->root = root;
    JS_SetOpaque(obj, ju);
    return obj;
}

static JsWidget *ui_root(JsUi *ju)
{
    JsWidget *jw = JS_GetOpaque(ju->root, S.widget_class);
    return jw && jw->w ? jw : NULL;
}

/* ---- Timers ------------------------------------------------------------- */

static Timer *timer_find(int id, Timer ***pprev)
{
    Timer **pt, *t;
    for (pt = &S.timers; (t = *pt); pt = &t->next) {
        if (t->id == id) {
            if (pprev)
                *pprev = pt;
            return t;
        }
    }
    return NULL;
}

static void timer_free(int id)
{
    Timer **pt, *t = timer_find(id, &pt);
    if (t) {
        *pt = t->next;
        JS_FreeValue(S.ctx, t->fn);
        free(t);
    }
}

static void on_timer(void *data)
{
    JSContext *ctx = S.ctx;
    Timer *t = data;
    int id = t->id, repeat = t->repeat;
    JSValue fn, arg, r;
    if (!timer_find(id, NULL))
        return;
    if (busy())
        return;
    fn = JS_DupValue(ctx, t->fn);
    arg = JS_NewInt32(ctx, id);
    r = JS_Call(ctx, fn, JS_UNDEFINED, 1, (JSValueConst *)&arg);
    JS_FreeValue(ctx, fn);
    if (!repeat)
        timer_free(id);         /* t may be gone already (timerStop) */
    after_call(r);
}

/* ---- A virtual list's cells --------------------------------------------- */

static const char *on_cell(MgfWidget *list, int row, int col, void *data)
{
    JSContext *ctx = S.ctx;
    JsWidget *jw = data;
    JSValue args[2], r;
    const char *s;
    if (busy() || !JS_IsFunction(ctx, jw->vcell))
        return "";
    args[0] = JS_NewInt32(ctx, row);
    args[1] = JS_NewInt32(ctx, col);
    r = JS_Call(ctx, jw->vcell, JS_UNDEFINED, 2, (JSValueConst *)args);
    if (JS_IsException(r)) {
        after_call(r);
        return "";
    }
    s = JS_IsUndefined(r) || JS_IsNull(r) ? NULL : JS_ToCString(ctx, r);
    JS_FreeValue(ctx, r);
    free(jw->vcell_text);
    jw->vcell_text = s ? strdup(s) : NULL;
    if (s)
        JS_FreeCString(ctx, s);
    else if (JS_HasException(ctx))
        after_call(JS_EXCEPTION);
    return jw->vcell_text ? jw->vcell_text : "";
}

/* ---- Widget methods ----------------------------------------------------- */

enum {
    /* making children */
    MK_VBOX, MK_HBOX, MK_GRID, MK_FORM, MK_PANEL, MK_GROUPBOX, MK_LABEL, MK_BUTTON,
    MK_CHECKBOX, MK_RADIO, MK_LINEEDIT, MK_TEXTEDIT, MK_SPINBOX, MK_SLIDER, MK_PROGRESS,
    MK_IMAGE, MK_SEPARATOR, MK_SPACER, MK_LISTBOX, MK_LISTVIEW, MK_COMBOBOX, MK_TREE,
    MK_TABS, MK_SCROLLAREA, MK_SPLITTER, MK_MENUBAR, MK_TOOLBAR, MK_STATUSBAR,
};

enum {
    /* every widget */
    W_ALIVE, W_TEXT, W_SET_TEXT, W_NAME, W_SET_NAME, W_CLASS_NAME, W_PARENT, W_WINDOW,
    W_FIND, W_CHILDREN, W_ENABLED, W_SET_ENABLED, W_VISIBLE, W_SET_VISIBLE, W_FOCUS,
    W_FOCUSED, W_FOCUS_WIDGET, W_CHECKED, W_SET_CHECKED, W_VALUE, W_SET_VALUE, W_SET_RANGE,
    W_GEOMETRY, W_WINDOW_RECT, W_SET_GEOMETRY, W_DESTROY, W_CLOSE, W_UPDATE, W_LAYOUT,
    W_RESIZE, W_ON, W_OFF, W_CANCEL, W_EMIT, W_CONTEXT_POS, W_SHORTCUT, W_POPUP, W_WIDGET_AT,
    /* layout */
    W_SET_STRETCH, W_SET_SPACING, W_SET_MARGINS, W_SET_ALIGN, W_SET_SIZE_HINT, W_SIZE_HINT,
    W_PLACE, W_COL_STRETCH, W_ROW_STRETCH, W_ROW,
    /* controls */
    W_SET_BUDDY, W_SET_WRAP, W_SET_DEFAULT, W_SET_CANCEL, W_SET_IMAGE, W_SET_PASSWORD,
    W_SET_MAX, W_SET_PLACEHOLDER, W_SET_READONLY, W_SET_COLOR,
    /* lists, combo boxes, tabs, bars */
    W_ADD, W_ADD_COLUMN, W_SET_MULTI, W_CELL, W_SET_CELL, W_SET_ICON, W_REMOVE, W_CLEAR,
    W_COUNT, W_SELECTED, W_SELECT, W_ROW_AT, W_SORT, W_SORT_COLUMN, W_SET_VIRTUAL,
    W_IS_OPEN, W_ADD_SEPARATOR, W_MESSAGE, W_SET_WIDGET, W_SCROLL_TO, W_OFFSET, W_SET_POS,
    W_POS,
    /* trees */
    W_ADD_ITEM, W_REMOVE_ITEM, W_ITEM_TEXT, W_SET_ITEM_TEXT, W_SET_ITEM_ICON, W_ITEM_CHILDREN,
    W_ITEM_PARENT, W_EXPAND, W_EXPANDED, W_SET_EXPANDABLE, W_CURRENT_ITEM,
    W_SET_CURRENT_ITEM, W_EVENT_ITEM,
    /* dialogs */
    W_BUTTONS, W_RUN, W_DONE,
    /* tests */
    W_REPAINT, W_PIXELS, W_FEED_MOUSE, W_FEED_KEY,
};

static JSValue js_widget_make(JSContext *ctx, JSValueConst this_val, int argc,
                              JSValueConst *argv, int magic)
{
    MgfWidget *p, *w = NULL;
    Strs st = { ctx };
    const char *s = NULL;
    int a = 0, b = 0, c = 0, flags = 0;
    JSValue r;

    if (get_widget(ctx, this_val, &p, 0) < 0)
        return JS_EXCEPTION;
    switch (magic) {
    case MK_GROUPBOX: case MK_LABEL: case MK_BUTTON: case MK_CHECKBOX: case MK_RADIO:
    case MK_LINEEDIT: case MK_TEXTEDIT:
        if (str_arg(&st, argc, argv, 0, "", 0, &s) < 0)
            goto fail;
        break;
    case MK_IMAGE:
        if (str_arg(&st, argc, argv, 0, NULL, 1, &s) < 0)
            goto fail;
        break;
    default:
        break;
    }
    switch (magic) {
    case MK_VBOX:       w = mgf_vbox(p); break;
    case MK_HBOX:       w = mgf_hbox(p); break;
    case MK_GRID:       w = mgf_grid(p); break;
    case MK_FORM:       w = mgf_form(p); break;
    case MK_PANEL:      w = mgf_panel(p); break;
    case MK_GROUPBOX:   w = mgf_groupbox(p, s); break;
    case MK_LABEL:      w = mgf_label(p, s); break;
    case MK_BUTTON:     w = mgf_button(p, s); break;
    case MK_CHECKBOX:   w = mgf_checkbox(p, s, bool_arg(ctx, argc, argv, 1, 0)); break;
    case MK_RADIO:      w = mgf_radio(p, s); break;
    case MK_LINEEDIT:   w = mgf_lineedit(p, s); break;
    case MK_TEXTEDIT:   w = mgf_textedit(p, s); break;
    case MK_SPINBOX:
    case MK_SLIDER:
        if (int_arg(ctx, argc, argv, 0, 0, &a) < 0 || int_arg(ctx, argc, argv, 1, 100, &b) < 0 ||
            int_arg(ctx, argc, argv, 2, a, &c) < 0)
            goto fail;
        if (magic == MK_SPINBOX) {
            w = mgf_spinbox(p, a, b, c);
        } else {
            flags = bool_arg(ctx, argc, argv, 3, 0) ? MGF_VERTICAL : 0;
            w = mgf_slider(p, a, b, c, flags);
        }
        break;
    case MK_PROGRESS:
        if (int_arg(ctx, argc, argv, 0, 100, &a) < 0)
            goto fail;
        w = mgf_progress(p, a);
        break;
    case MK_IMAGE:      w = mgf_image(p, s); break;
    case MK_SEPARATOR:  w = mgf_separator(p); break;
    case MK_SPACER:     w = mgf_spacer(p); break;
    case MK_LISTBOX:    w = mgf_listbox(p); break;
    case MK_LISTVIEW:   w = mgf_listview(p); break;
    case MK_COMBOBOX:   w = mgf_combobox(p); break;
    case MK_TREE:       w = mgf_tree(p); break;
    case MK_TABS:       w = mgf_tabs(p); break;
    case MK_SCROLLAREA: w = mgf_scrollarea(p); break;
    case MK_SPLITTER:
        w = mgf_splitter(p, bool_arg(ctx, argc, argv, 0, 0) ? MGF_VERTICAL : 0);
        break;
    case MK_MENUBAR:    w = mgf_menubar(p); break;
    case MK_TOOLBAR:    w = mgf_toolbar(p); break;
    case MK_STATUSBAR:  w = mgf_statusbar(p); break;
    }
    strs_free(&st);
    if (!w)
        return check(ctx, JS_ThrowInternalError(ctx, "the widget could not be made"));
    r = widget_value(ctx, w);
    return check(ctx, r);
fail:
    strs_free(&st);
    return JS_EXCEPTION;
}

static const struct { const char *name; int align; } align_names[] = {
    { "fill", MGF_ALIGN_FILL }, { "start", MGF_ALIGN_START },
    { "center", MGF_ALIGN_CENTER }, { "end", MGF_ALIGN_END },
};

static const char *method_name(int magic);

static int is(const char *cls, const char *name)
{
    return !strcmp(cls, name);
}

static JSValue no_such(JSContext *ctx, const char *method, MgfWidget *w)
{
    return JS_ThrowTypeError(ctx, "%s: not for a %s", method, class_of(w));
}

static JSValue js_widget_call(JSContext *ctx, JSValueConst this_val, int argc,
                              JSValueConst *argv, int magic)
{
    JsWidget *jw = JS_GetOpaque2(ctx, this_val, S.widget_class);
    Strs st = { ctx };
    MgfWidget *w, *o = NULL;
    MgfTreeItem *it = NULL, *it2;
    const char *s = NULL, *cls;
    int a = 0, b = 0, c = 0, d = 0, i;
    JSValue r = JS_UNDEFINED, arr;

    if (!jw)
        return JS_EXCEPTION;
    if (magic == W_ALIVE)
        return JS_NewBool(ctx, jw->w != NULL);
    if (!jw->w)
        return JS_ThrowTypeError(ctx, "the widget is destroyed");
    w = jw->w;
    cls = class_of(w);

#define SELF JS_DupValue(ctx, this_val)
#define INT(i, def, out) if (int_arg(ctx, argc, argv, i, def, out) < 0) goto fail
#define STR(i, def, out) if (str_arg(&st, argc, argv, i, def, 0, out) < 0) goto fail
#define STRN(i, out) if (str_arg(&st, argc, argv, i, NULL, 1, out) < 0) goto fail
#define WIDGET(i, out, nullable) \
    if (get_widget(ctx, i < argc ? argv[i] : JS_UNDEFINED, out, nullable) < 0) goto fail
#define ITEM(i, out, nullable) \
    if (get_item(ctx, i < argc ? argv[i] : JS_UNDEFINED, jw, out, nullable) < 0) goto fail
#define NEED(c) if (!(c)) { r = no_such(ctx, method_name(magic), w); goto fail; }

    switch (magic) {
    /* ---- every widget ---- */
    case W_TEXT:
        r = JS_NewString(ctx, mgf_text(w));
        break;
    case W_SET_TEXT:
        STR(0, NULL, &s);
        mgf_set_text(w, s);
        r = SELF;
        break;
    case W_NAME:
        s = mgf_name(w);
        r = s && *s ? JS_NewString(ctx, s) : JS_NULL;
        s = NULL;
        break;
    case W_SET_NAME:
        STR(0, NULL, &s);
        mgf_set_name(w, s);
        r = SELF;
        break;
    case W_CLASS_NAME:
        r = JS_NewString(ctx, cls);
        break;
    case W_PARENT:
        r = widget_value(ctx, mgf_parent(w));
        break;
    case W_WINDOW:
        r = widget_value(ctx, mgf_window_of(w));
        break;
    case W_FIND:
        STR(0, NULL, &s);
        r = widget_value(ctx, mgf_find(w, s));
        break;
    case W_CHILDREN:
        r = JS_NewArray(ctx);
        for (i = 0, o = mgf_first_child(w); o; o = mgf_next_sibling(o), i++) {
            JSValue v = widget_value(ctx, o);
            if (JS_IsException(v)) {
                JS_FreeValue(ctx, r);
                r = v;
                goto fail;
            }
            JS_SetPropertyUint32(ctx, r, i, v);
        }
        break;
    case W_ENABLED:
        r = JS_NewBool(ctx, mgf_enabled(w));
        break;
    case W_SET_ENABLED:
        mgf_set_enabled(w, bool_arg(ctx, argc, argv, 0, 1));
        r = SELF;
        break;
    case W_VISIBLE:
        r = JS_NewBool(ctx, mgf_visible(w));
        break;
    case W_SET_VISIBLE:
        mgf_set_visible(w, bool_arg(ctx, argc, argv, 0, 1));
        r = SELF;
        break;
    case W_FOCUS:
        mgf_set_focus(w);
        r = SELF;
        break;
    case W_FOCUSED:
        r = JS_NewBool(ctx, mgf_focused(w));
        break;
    case W_FOCUS_WIDGET:
        r = widget_value(ctx, mgf_focus(mgf_window_of(w)));
        break;
    case W_CHECKED:
        r = JS_NewBool(ctx, mgf_checked(w));
        break;
    case W_SET_CHECKED:
        mgf_set_checked(w, bool_arg(ctx, argc, argv, 0, 1));
        r = SELF;
        break;
    case W_VALUE:
        if (is(cls, "list"))
            a = mgf_list_current(w);
        else if (is(cls, "combobox"))
            a = mgf_combo_current(w);
        else if (is(cls, "tabs"))
            a = mgf_tabs_current(w);
        else if (is(cls, "splitter"))
            a = mgf_splitter_pos(w);
        else {
            r = JS_NewInt32(ctx, mgf_value(w));
            break;
        }
        r = a < 0 ? JS_NULL : JS_NewInt32(ctx, a);
        break;
    case W_SET_VALUE:
        if (argc > 0 && JS_IsNull(argv[0]))
            a = -1;
        else
            INT(0, 0, &a);
        if (is(cls, "list"))
            mgf_list_set_current(w, a);
        else if (is(cls, "combobox"))
            mgf_combo_set_current(w, a);
        else if (is(cls, "tabs"))
            mgf_tabs_set_current(w, a);
        else if (is(cls, "splitter"))
            mgf_splitter_set_pos(w, a);
        else
            mgf_set_value(w, a);
        r = SELF;
        break;
    case W_SET_RANGE:
        INT(0, 0, &a);
        INT(1, 100, &b);
        mgf_set_range(w, a, b);
        r = SELF;
        break;
    case W_GEOMETRY:
        r = rect_value(ctx, mgf_geometry(w));
        break;
    case W_WINDOW_RECT:
        r = rect_value(ctx, mgf_window_rect(w));
        break;
    case W_SET_GEOMETRY:
        INT(0, 0, &a);
        INT(1, 0, &b);
        INT(2, 0, &c);
        INT(3, 0, &d);
        mgf_set_geometry(w, a, b, c, d);
        r = SELF;
        break;
    case W_DESTROY:
        mgf_destroy(w);
        break;
    case W_CLOSE:
        mgf_close(mgf_window_of(w));
        break;
    case W_UPDATE:
        mgf_update(w);
        r = SELF;
        break;
    case W_LAYOUT:
        mgf_layout(mgf_window_of(w));
        r = SELF;
        break;
    case W_RESIZE:
        INT(0, 0, &a);
        INT(1, 0, &b);
        r = JS_NewBool(ctx, mgf_window_resize(mgf_window_of(w), a, b) == 0);
        break;
    case W_ON:
        if (argc < 1 || signal_arg(ctx, argv[0], &a) < 0 || fn_arg(ctx, argc, argv, 1) < 0)
            goto fail;
        if (widget_on(ctx, jw, a, argv[1]) < 0)
            goto fail;
        r = SELF;
        break;
    case W_OFF:
        if (argc < 1 || signal_arg(ctx, argv[0], &a) < 0)
            goto fail;
        widget_off(ctx, jw, a, argc > 1 ? argv[1] : JS_UNDEFINED);
        r = SELF;
        break;
    case W_CANCEL:
        mgf_cancel(w);
        break;
    case W_EMIT:
        if (argc < 1 || signal_arg(ctx, argv[0], &a) < 0)
            goto fail;
        r = JS_NewBool(ctx, mgf_emit(w, a));
        break;
    case W_CONTEXT_POS:
        mgf_context_pos(w, &a, &b);
        r = xy_value(ctx, a, b);
        break;
    case W_SHORTCUT: {
        Handler *h;
        STR(0, NULL, &s);
        if (fn_arg(ctx, argc, argv, 1) < 0)
            goto fail;
        o = mgf_window_of(w);
        if (o != w) {
            r = JS_ThrowTypeError(ctx, "shortcut: a window's");
            goto fail;
        }
        h = handler_new(ctx, jw, -1, argv[1]);
        if (!h)
            goto fail;
        if (mgf_shortcut(w, s, on_signal, h) < 0) {
            jw->handlers = h->next;
            JS_FreeValue(ctx, h->fn);
            free(h);
            r = JS_ThrowTypeError(ctx, "not a shortcut: %s", s);
            goto fail;
        }
        r = SELF;
        break;
    }
    case W_POPUP: {
        JsMenu *jm = get_menu(ctx, argc > 0 ? argv[0] : JS_UNDEFINED);
        JsWidget *win;
        Keep *k;
        if (!jm)
            goto fail;
        INT(1, 0, &a);
        INT(2, 0, &b);
        /* the window keeps the menu while it may be shown */
        win = map_get(&S.widgets, mgf_window_of(w));
        for (k = win ? win->keep : NULL; k; k = k->next)
            if (JS_IsStrictEqual(ctx, k->v, argv[0]))
                break;
        if (win && !k && keep_value(win, ctx, argv[0]) < 0)
            goto fail;
        mgf_menu_popup(jm->m, w, a, b);
        break;
    }
    case W_WIDGET_AT:
        INT(0, 0, &a);
        INT(1, 0, &b);
        r = widget_value(ctx, mgf_widget_at(w, a, b, NULL, NULL));
        break;

    /* ---- layout ---- */
    case W_SET_STRETCH:
        INT(0, 1, &a);
        mgf_set_stretch(w, a);
        r = SELF;
        break;
    case W_SET_SPACING:
        INT(0, 6, &a);
        mgf_set_spacing(w, a);
        r = SELF;
        break;
    case W_SET_MARGINS:
        INT(0, 8, &a);
        mgf_set_margins(w, a);
        r = SELF;
        break;
    case W_SET_ALIGN:
        STR(0, NULL, &s);
        for (i = 0; i < (int)countof(align_names); i++)
            if (!strcmp(s, align_names[i].name))
                break;
        if (i == (int)countof(align_names)) {
            r = JS_ThrowTypeError(ctx, "align: fill, start, center or end, not %s", s);
            goto fail;
        }
        mgf_set_align(w, align_names[i].align);
        r = SELF;
        break;
    case W_SET_SIZE_HINT:
        INT(0, -1, &a);
        INT(1, -1, &b);
        mgf_set_size_hint(w, a, b);
        r = SELF;
        break;
    case W_SIZE_HINT:
        mgf_size_hint(w, &a, &b);
        r = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, r, "width", JS_NewInt32(ctx, a));
        JS_SetPropertyStr(ctx, r, "height", JS_NewInt32(ctx, b));
        break;
    case W_PLACE:
        INT(0, 0, &a);
        INT(1, 0, &b);
        INT(2, 1, &c);
        INT(3, 1, &d);
        mgf_grid_cell(w, a, b, c, d);
        r = SELF;
        break;
    case W_COL_STRETCH:
    case W_ROW_STRETCH:
        NEED(is(cls, "grid") || is(cls, "form"));
        INT(0, 0, &a);
        INT(1, 1, &b);
        if (magic == W_COL_STRETCH)
            mgf_grid_col_stretch(w, a, b);
        else
            mgf_grid_row_stretch(w, a, b);
        r = SELF;
        break;
    case W_ROW:
        STR(0, NULL, &s);
        WIDGET(1, &o, 0);
        if (mgf_parent(o) != w) {
            r = JS_ThrowTypeError(ctx, "row: the field must be made in the form");
            goto fail;
        }
        r = widget_value(ctx, mgf_form_row(w, s, o));
        break;

    /* ---- controls ---- */
    case W_SET_BUDDY:
        WIDGET(0, &o, 0);
        mgf_label_set_buddy(w, o);
        r = SELF;
        break;
    case W_SET_WRAP:
        INT(0, 2, &a);
        mgf_label_set_wrap(w, a);
        r = SELF;
        break;
    case W_SET_DEFAULT:
        mgf_button_set_default(w, bool_arg(ctx, argc, argv, 0, 1));
        r = SELF;
        break;
    case W_SET_CANCEL:
        mgf_button_set_cancel(w, bool_arg(ctx, argc, argv, 0, 1));
        r = SELF;
        break;
    case W_SET_IMAGE:
        STRN(0, &s);
        a = mgf_image_set(w, s);
        if (a != 0) {
            r = JS_ThrowTypeError(ctx, "setImage: %s: error %d", s ? s : "(none)", a);
            goto fail;
        }
        r = SELF;
        break;
    case W_SET_PASSWORD:
        mgf_lineedit_set_password(w, bool_arg(ctx, argc, argv, 0, 1));
        r = SELF;
        break;
    case W_SET_MAX:
        INT(0, 0, &a);
        mgf_lineedit_set_max(w, a);
        r = SELF;
        break;
    case W_SET_PLACEHOLDER:
        STR(0, "", &s);
        mgf_lineedit_set_placeholder(w, s);
        r = SELF;
        break;
    case W_SET_READONLY:
        mgf_textedit_set_readonly(w, bool_arg(ctx, argc, argv, 0, 1));
        r = SELF;
        break;
    case W_SET_COLOR:
        if (argc > 0 && JS_IsNull(argv[0]))
            a = -1;
        else
            INT(0, -1, &a);
        mgf_slider_set_color(w, a);
        r = SELF;
        break;

    /* ---- lists, combo boxes, tabs, bars ---- */
    case W_ADD:
        if (is(cls, "list")) {
            STR(0, "", &s);
            r = JS_NewInt32(ctx, mgf_list_add(w, s));
        } else if (is(cls, "combobox")) {
            STR(0, "", &s);
            r = JS_NewInt32(ctx, mgf_combo_add(w, s));
        } else if (is(cls, "tabs")) {
            STR(0, "", &s);
            r = widget_value(ctx, mgf_tabs_add(w, s));
        } else if (is(cls, "toolbar")) {
            const uint8_t *px = NULL;
            STR(0, "", &s);
            if (argc > 1 && !JS_IsUndefined(argv[1]) && !JS_IsNull(argv[1])) {
                INT(2, 16, &a);
                INT(3, a, &b);
                px = rgba_arg(ctx, jw, argv[1], a, b);
                if (!px)
                    goto fail;
            }
            r = widget_value(ctx, mgf_toolbar_add(w, s, px, a, b));
        } else if (is(cls, "menubar")) {
            JsMenu *jm;
            STR(0, NULL, &s);
            jm = get_menu(ctx, argc > 1 ? argv[1] : JS_UNDEFINED);
            if (!jm)
                goto fail;
            if (jm->owned) {
                r = JS_ThrowTypeError(ctx, "the menu is already given to a menu bar or a submenu");
                goto fail;
            }
            if (keep_value(jw, ctx, argv[1]) < 0)
                goto fail;
            jm->owned = 1;
            mgf_menubar_add(w, s, jm->m);
            r = SELF;
        } else {
            NEED(0);
        }
        break;
    case W_ADD_COLUMN:
        STR(0, "", &s);
        INT(1, -1, &a);
        r = JS_NewInt32(ctx, mgf_list_add_column(w, s, a));
        break;
    case W_SET_MULTI:
        mgf_list_set_multi(w, bool_arg(ctx, argc, argv, 0, 1));
        r = SELF;
        break;
    case W_CELL:
        INT(0, 0, &a);
        INT(1, 0, &b);
        r = JS_NewString(ctx, mgf_list_cell(w, a, b));
        break;
    case W_SET_CELL:
        INT(0, 0, &a);
        INT(1, 0, &b);
        STR(2, "", &s);
        mgf_list_set_cell(w, a, b, s);
        r = SELF;
        break;
    case W_SET_ICON: {
        const uint8_t *px;
        INT(0, 0, &a);
        INT(2, 16, &b);
        INT(3, b, &c);
        px = rgba_arg(ctx, jw, argc > 1 ? argv[1] : JS_UNDEFINED, b, c);
        if (!px)
            goto fail;
        mgf_list_set_icon(w, a, px, b, c);
        r = SELF;
        break;
    }
    case W_REMOVE:
        INT(0, 0, &a);
        mgf_list_remove(w, a);
        r = SELF;
        break;
    case W_CLEAR:
        if (is(cls, "list"))
            mgf_list_clear(w);
        else if (is(cls, "combobox"))
            mgf_combo_clear(w);
        else if (is(cls, "tree")) {
            items_kill(jw, NULL);
            mgf_tree_clear(w);
        } else
            NEED(0);
        r = SELF;
        break;
    case W_COUNT:
        if (is(cls, "list"))
            r = JS_NewInt32(ctx, mgf_list_count(w));
        else if (is(cls, "combobox"))
            r = JS_NewInt32(ctx, mgf_combo_count(w));
        else
            NEED(0);
        break;
    case W_SELECTED:
        INT(0, 0, &a);
        r = JS_NewBool(ctx, mgf_list_selected(w, a));
        break;
    case W_SELECT:
        INT(0, 0, &a);
        mgf_list_select(w, a, bool_arg(ctx, argc, argv, 1, 1));
        r = SELF;
        break;
    case W_ROW_AT:
        INT(0, 0, &a);
        INT(1, 0, &b);
        a = mgf_list_row_at(w, a, b);
        r = a < 0 ? JS_NULL : JS_NewInt32(ctx, a);
        break;
    case W_SORT:
        if (is(cls, "tree")) {
            ITEM(0, &it, 1);
            mgf_tree_sort(w, it);
        } else {
            INT(0, 0, &a);
            mgf_list_sort(w, a, bool_arg(ctx, argc, argv, 1, 0));
        }
        r = SELF;
        break;
    case W_SORT_COLUMN:
        a = mgf_list_sort_column(w, &b);
        if (a < 0) {
            r = JS_NULL;
        } else {
            r = JS_NewObject(ctx);
            JS_SetPropertyStr(ctx, r, "column", JS_NewInt32(ctx, a));
            JS_SetPropertyStr(ctx, r, "descending", JS_NewBool(ctx, b));
        }
        break;
    case W_SET_VIRTUAL:
        INT(0, 0, &a);
        if (fn_arg(ctx, argc, argv, 1) < 0)
            goto fail;
        JS_FreeValue(ctx, jw->vcell);
        jw->vcell = JS_DupValue(ctx, argv[1]);
        mgf_list_set_virtual(w, a, on_cell, jw);
        r = SELF;
        break;
    case W_IS_OPEN:
        r = JS_NewBool(ctx, mgf_combo_is_open(w));
        break;
    case W_ADD_SEPARATOR:
        mgf_toolbar_add_separator(w);
        r = SELF;
        break;
    case W_MESSAGE:
        STR(0, "", &s);
        mgf_statusbar_message(w, s);
        r = SELF;
        break;
    case W_SET_WIDGET:
        WIDGET(0, &o, 0);
        mgf_scrollarea_set_widget(w, o);
        r = SELF;
        break;
    case W_SCROLL_TO:
        INT(0, 0, &a);
        INT(1, 0, &b);
        mgf_scrollarea_scroll_to(w, a, b);
        r = SELF;
        break;
    case W_OFFSET:
        mgf_scrollarea_offset(w, &a, &b);
        r = xy_value(ctx, a, b);
        break;
    case W_SET_POS:
        INT(0, 0, &a);
        mgf_splitter_set_pos(w, a);
        r = SELF;
        break;
    case W_POS:
        a = mgf_splitter_pos(w);
        r = a < 0 ? JS_NULL : JS_NewInt32(ctx, a);
        break;

    /* ---- trees ---- */
    case W_ADD_ITEM:
        NEED(is(cls, "tree"));
        ITEM(0, &it, 1);
        STR(1, "", &s);
        r = item_value(ctx, jw, mgf_tree_add(w, it, s));
        break;
    case W_REMOVE_ITEM:
        NEED(is(cls, "tree"));
        ITEM(0, &it, 0);
        items_kill(jw, it);
        mgf_tree_remove(w, it);
        r = SELF;
        break;
    case W_ITEM_TEXT:
        NEED(is(cls, "tree"));
        ITEM(0, &it, 0);
        s = mgf_tree_text(it);
        r = JS_NewString(ctx, s ? s : "");
        s = NULL;
        break;
    case W_SET_ITEM_TEXT:
        NEED(is(cls, "tree"));
        ITEM(0, &it, 0);
        STR(1, "", &s);
        mgf_tree_set_text(w, it, s);
        r = SELF;
        break;
    case W_SET_ITEM_ICON: {
        const uint8_t *px;
        NEED(is(cls, "tree"));
        ITEM(0, &it, 0);
        INT(2, 16, &b);
        INT(3, b, &c);
        px = rgba_arg(ctx, jw, argc > 1 ? argv[1] : JS_UNDEFINED, b, c);
        if (!px)
            goto fail;
        mgf_tree_set_icon(w, it, px, b, c);
        r = SELF;
        break;
    }
    case W_ITEM_CHILDREN:
        NEED(is(cls, "tree"));
        ITEM(0, &it, 1);
        r = JS_NewArray(ctx);
        for (i = 0, it2 = mgf_tree_first_child(w, it); it2; it2 = mgf_tree_next_sibling(it2), i++) {
            JSValue v = item_value(ctx, jw, it2);
            if (JS_IsException(v)) {
                JS_FreeValue(ctx, r);
                r = v;
                goto fail;
            }
            JS_SetPropertyUint32(ctx, r, i, v);
        }
        break;
    case W_ITEM_PARENT:
        NEED(is(cls, "tree"));
        ITEM(0, &it, 0);
        r = item_value(ctx, jw, mgf_tree_parent(it));
        break;
    case W_EXPAND:
        NEED(is(cls, "tree"));
        ITEM(0, &it, 0);
        mgf_tree_expand(w, it, bool_arg(ctx, argc, argv, 1, 1));
        r = SELF;
        break;
    case W_EXPANDED:
        NEED(is(cls, "tree"));
        ITEM(0, &it, 0);
        r = JS_NewBool(ctx, mgf_tree_expanded(it));
        break;
    case W_SET_EXPANDABLE:
        NEED(is(cls, "tree"));
        ITEM(0, &it, 0);
        mgf_tree_set_expandable(it, bool_arg(ctx, argc, argv, 1, 1));
        r = SELF;
        break;
    case W_CURRENT_ITEM:
        NEED(is(cls, "tree"));
        r = item_value(ctx, jw, mgf_tree_current(w));
        break;
    case W_SET_CURRENT_ITEM:
        NEED(is(cls, "tree"));
        ITEM(0, &it, 1);
        mgf_tree_set_current(w, it);
        r = SELF;
        break;
    case W_EVENT_ITEM:
        NEED(is(cls, "tree"));
        r = item_value(ctx, jw, mgf_tree_event_item(w));
        break;

    /* ---- dialogs ---- */
    case W_BUTTONS:
        WIDGET(0, &o, 0);
        STR(1, "okcancel", &s);
        a = (strstr(s, "ok") ? MGF_OK : 0) | (strstr(s, "cancel") ? MGF_CANCEL : 0);
        if (!a) {
            r = JS_ThrowTypeError(ctx, "buttons: \"ok\", \"cancel\" or \"okcancel\"");
            goto fail;
        }
        r = widget_value(ctx, mgf_dialog_buttons(w, o, a));
        break;
    case W_RUN:
        if (loop_enter(ctx, w) < 0)
            goto fail;
        a = mgf_dialog_run(w);
        loop_leave();
        r = JS_NewInt32(ctx, a);
        break;
    case W_DONE:
        INT(0, 1, &a);
        mgf_dialog_done(w, a);
        break;

    /* ---- tests ---- */
    case W_REPAINT:
        r = JS_NewBool(ctx, mgf_repaint(mgf_window_of(w)));
        break;
    case W_PIXELS: {
        const uint32_t *px = mgf_window_pixels(mgf_window_of(w), &a, &b);
        JSValue buf;
        if (!px) {
            r = JS_NULL;
            break;
        }
        buf = JS_NewArrayBufferCopy(ctx, (const uint8_t *)px, (size_t)a * b * 4);
        if (JS_IsException(buf)) {
            r = buf;
            goto fail;
        }
        arr = JS_NewTypedArray(ctx, 1, (JSValueConst *)&buf, JS_TYPED_ARRAY_UINT32);
        JS_FreeValue(ctx, buf);
        if (JS_IsException(arr)) {
            r = arr;
            goto fail;
        }
        r = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, r, "width", JS_NewInt32(ctx, a));
        JS_SetPropertyStr(ctx, r, "height", JS_NewInt32(ctx, b));
        JS_SetPropertyStr(ctx, r, "data", arr);
        break;
    }
    case W_FEED_MOUSE: {
        int e;
        INT(0, 0, &a);
        INT(1, 0, &b);
        INT(2, 0, &c);
        INT(3, 0, &d);
        INT(4, 0, &e);
        mgf_feed_mouse(mgf_window_of(w), a, b, c, d, e);
        r = SELF;
        break;
    }
    case W_FEED_KEY:
        INT(0, 0, &a);
        INT(1, 0, &b);
        INT(2, 1, &c);
        INT(3, 0, &d);
        STR(4, "", &s);
        mgf_feed_key(mgf_window_of(w), a, b, c, d, s);
        r = SELF;
        break;
    default:
        r = JS_ThrowInternalError(ctx, "no such method");
        goto fail;
    }
    strs_free(&st);
    return check(ctx, r);
fail:
    strs_free(&st);
    if (!JS_IsException(r))
        JS_FreeValue(ctx, r);
    return JS_EXCEPTION;
#undef SELF
#undef INT
#undef STR
#undef STRN
#undef WIDGET
#undef ITEM
#undef NEED
}

#define MK(name, m) JS_CFUNC_MAGIC_DEF(name, 0, js_widget_make, m)
#define WM(name, n, m) JS_CFUNC_MAGIC_DEF(name, n, js_widget_call, m)

static const JSCFunctionListEntry widget_funcs[] = {
    MK("vbox", MK_VBOX), MK("hbox", MK_HBOX), MK("grid", MK_GRID), MK("form", MK_FORM),
    MK("panel", MK_PANEL), MK("groupbox", MK_GROUPBOX), MK("label", MK_LABEL),
    MK("button", MK_BUTTON), MK("checkbox", MK_CHECKBOX), MK("radio", MK_RADIO),
    MK("lineedit", MK_LINEEDIT), MK("textedit", MK_TEXTEDIT), MK("spinbox", MK_SPINBOX),
    MK("slider", MK_SLIDER), MK("progress", MK_PROGRESS), MK("image", MK_IMAGE),
    MK("separator", MK_SEPARATOR), MK("spacer", MK_SPACER), MK("listbox", MK_LISTBOX),
    MK("listview", MK_LISTVIEW), MK("combobox", MK_COMBOBOX), MK("tree", MK_TREE),
    MK("tabs", MK_TABS), MK("scrollarea", MK_SCROLLAREA), MK("splitter", MK_SPLITTER),
    MK("menubar", MK_MENUBAR), MK("toolbar", MK_TOOLBAR), MK("statusbar", MK_STATUSBAR),

    WM("alive", 0, W_ALIVE), WM("text", 0, W_TEXT), WM("setText", 1, W_SET_TEXT),
    WM("name", 0, W_NAME), WM("setName", 1, W_SET_NAME), WM("className", 0, W_CLASS_NAME),
    WM("parent", 0, W_PARENT), WM("window", 0, W_WINDOW), WM("find", 1, W_FIND),
    WM("children", 0, W_CHILDREN), WM("enabled", 0, W_ENABLED),
    WM("setEnabled", 1, W_SET_ENABLED), WM("visible", 0, W_VISIBLE),
    WM("setVisible", 1, W_SET_VISIBLE), WM("focus", 0, W_FOCUS), WM("focused", 0, W_FOCUSED),
    WM("focusWidget", 0, W_FOCUS_WIDGET), WM("checked", 0, W_CHECKED),
    WM("setChecked", 1, W_SET_CHECKED), WM("value", 0, W_VALUE), WM("setValue", 1, W_SET_VALUE),
    WM("setRange", 2, W_SET_RANGE), WM("geometry", 0, W_GEOMETRY),
    WM("windowRect", 0, W_WINDOW_RECT), WM("setGeometry", 4, W_SET_GEOMETRY),
    WM("destroy", 0, W_DESTROY), WM("close", 0, W_CLOSE), WM("update", 0, W_UPDATE),
    WM("layout", 0, W_LAYOUT), WM("resize", 2, W_RESIZE), WM("on", 2, W_ON),
    WM("off", 2, W_OFF), WM("cancel", 0, W_CANCEL), WM("emit", 1, W_EMIT),
    WM("contextPos", 0, W_CONTEXT_POS), WM("shortcut", 2, W_SHORTCUT),
    WM("popup", 3, W_POPUP), WM("widgetAt", 2, W_WIDGET_AT),

    WM("setStretch", 1, W_SET_STRETCH), WM("setSpacing", 1, W_SET_SPACING),
    WM("setMargins", 1, W_SET_MARGINS), WM("setAlign", 1, W_SET_ALIGN),
    WM("setSizeHint", 2, W_SET_SIZE_HINT), WM("sizeHint", 0, W_SIZE_HINT),
    WM("place", 4, W_PLACE), WM("colStretch", 2, W_COL_STRETCH),
    WM("rowStretch", 2, W_ROW_STRETCH), WM("row", 2, W_ROW),

    WM("setBuddy", 1, W_SET_BUDDY), WM("setWrap", 1, W_SET_WRAP),
    WM("setDefault", 1, W_SET_DEFAULT), WM("setCancel", 1, W_SET_CANCEL),
    WM("setImage", 1, W_SET_IMAGE), WM("setPassword", 1, W_SET_PASSWORD),
    WM("setMax", 1, W_SET_MAX), WM("setPlaceholder", 1, W_SET_PLACEHOLDER),
    WM("setReadonly", 1, W_SET_READONLY), WM("setColor", 1, W_SET_COLOR),

    WM("add", 1, W_ADD), WM("addColumn", 2, W_ADD_COLUMN), WM("setMulti", 1, W_SET_MULTI),
    WM("cell", 2, W_CELL), WM("setCell", 3, W_SET_CELL), WM("setIcon", 4, W_SET_ICON),
    WM("remove", 1, W_REMOVE), WM("clear", 0, W_CLEAR), WM("count", 0, W_COUNT),
    WM("selected", 1, W_SELECTED), WM("select", 2, W_SELECT), WM("rowAt", 2, W_ROW_AT),
    WM("sort", 2, W_SORT), WM("sortColumn", 0, W_SORT_COLUMN),
    WM("setVirtual", 2, W_SET_VIRTUAL), WM("isOpen", 0, W_IS_OPEN),
    WM("addSeparator", 0, W_ADD_SEPARATOR), WM("message", 1, W_MESSAGE),
    WM("setWidget", 1, W_SET_WIDGET), WM("scrollTo", 2, W_SCROLL_TO),
    WM("offset", 0, W_OFFSET), WM("setPos", 1, W_SET_POS), WM("pos", 0, W_POS),

    WM("addItem", 2, W_ADD_ITEM), WM("removeItem", 1, W_REMOVE_ITEM),
    WM("itemText", 1, W_ITEM_TEXT), WM("setItemText", 2, W_SET_ITEM_TEXT),
    WM("setItemIcon", 4, W_SET_ITEM_ICON), WM("itemChildren", 1, W_ITEM_CHILDREN),
    WM("itemParent", 1, W_ITEM_PARENT), WM("expand", 2, W_EXPAND),
    WM("expanded", 1, W_EXPANDED), WM("setExpandable", 2, W_SET_EXPANDABLE),
    WM("currentItem", 0, W_CURRENT_ITEM), WM("setCurrentItem", 1, W_SET_CURRENT_ITEM),
    WM("eventItem", 0, W_EVENT_ITEM),

    WM("buttons", 2, W_BUTTONS), WM("run", 0, W_RUN), WM("done", 1, W_DONE),

    WM("repaint", 0, W_REPAINT), WM("pixels", 0, W_PIXELS),
    WM("feedMouse", 5, W_FEED_MOUSE), WM("feedKey", 5, W_FEED_KEY),

    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "Widget", JS_PROP_CONFIGURABLE),
};

static const char *method_name(int magic)
{
    size_t i;
    for (i = 0; i < countof(widget_funcs); i++)
        if (widget_funcs[i].def_type == JS_DEF_CFUNC && widget_funcs[i].magic == magic &&
            widget_funcs[i].u.func.cfunc.generic_magic == js_widget_call)
            return widget_funcs[i].name;
    return "?";
}

/* ---- Menu and MenuItem methods ------------------------------------------ */

enum { M_ADD, M_ADD_SUBMENU, M_ADD_SEPARATOR, M_ALIVE };

static JSValue js_menu_call(JSContext *ctx, JSValueConst this_val, int argc,
                            JSValueConst *argv, int magic)
{
    JsMenu *jm = JS_GetOpaque2(ctx, this_val, S.menu_class), *sub;
    Strs st = { ctx };
    const char *text = NULL, *shortcut = NULL;
    JSValue r = JS_UNDEFINED;

    if (!jm)
        return JS_EXCEPTION;
    if (magic == M_ALIVE)
        return JS_NewBool(ctx, jm->m != NULL);
    if (!get_menu(ctx, this_val))
        return JS_EXCEPTION;
    switch (magic) {
    case M_ADD: {
        MenuEntry *e;
        JsMenuItem *ji;
        JSValueConst opts;
        JSValue item, v;
        if (str_arg(&st, argc, argv, 0, NULL, 0, &text) < 0 ||
            str_arg(&st, argc, argv, 1, NULL, 1, &shortcut) < 0 || fn_arg(ctx, argc, argv, 2) < 0)
            goto fail;
        e = calloc(1, sizeof(*e));
        ji = calloc(1, sizeof(*ji));
        item = JS_NewObjectClass(ctx, S.menuitem_class);
        if (!e || !ji || JS_IsException(item)) {
            free(e);
            free(ji);
            if (!JS_IsException(item))
                JS_FreeValue(ctx, item);
            JS_ThrowOutOfMemory(ctx);
            goto fail;
        }
        e->mi = mgf_menu_add(jm->m, text, shortcut, on_menu, e);
        ji->mi = e->mi;
        ji->menu = JS_DupValue(ctx, this_val);
        JS_SetOpaque(item, ji);
        e->fn = JS_DupValue(ctx, argv[2]);
        e->item = JS_DupValue(ctx, item);
        e->next = jm->entries;
        jm->entries = e;
        opts = argc > 3 ? argv[3] : JS_UNDEFINED;
        if (JS_IsObject(opts)) {
            v = JS_GetPropertyStr(ctx, opts, "checkable");
            if (!JS_IsUndefined(v))
                mgf_menu_item_set_checkable(e->mi, JS_ToBool(ctx, v));
            JS_FreeValue(ctx, v);
            v = JS_GetPropertyStr(ctx, opts, "checked");
            if (!JS_IsUndefined(v)) {
                mgf_menu_item_set_checkable(e->mi, 1);
                mgf_menu_item_set_checked(e->mi, JS_ToBool(ctx, v));
            }
            JS_FreeValue(ctx, v);
            v = JS_GetPropertyStr(ctx, opts, "enabled");
            if (!JS_IsUndefined(v))
                mgf_menu_item_set_enabled(e->mi, JS_ToBool(ctx, v));
            JS_FreeValue(ctx, v);
        }
        r = item;
        break;
    }
    case M_ADD_SUBMENU: {
        Keep *k;
        if (str_arg(&st, argc, argv, 0, NULL, 0, &text) < 0)
            goto fail;
        sub = get_menu(ctx, argc > 1 ? argv[1] : JS_UNDEFINED);
        if (!sub)
            goto fail;
        if (sub->owned || sub == jm) {
            JS_ThrowTypeError(ctx, "the menu is already given to a menu bar or a submenu");
            goto fail;
        }
        k = malloc(sizeof(*k));
        if (!k) {
            JS_ThrowOutOfMemory(ctx);
            goto fail;
        }
        k->v = JS_DupValue(ctx, argv[1]);
        k->next = jm->keep;
        jm->keep = k;
        sub->owned = 1;
        mgf_menu_add_submenu(jm->m, text, sub->m);
        r = JS_DupValue(ctx, this_val);
        break;
    }
    case M_ADD_SEPARATOR:
        mgf_menu_add_separator(jm->m);
        r = JS_DupValue(ctx, this_val);
        break;
    }
    strs_free(&st);
    return r;
fail:
    strs_free(&st);
    return JS_EXCEPTION;
}

enum { MI_TEXT, MI_CHECKED, MI_SET_CHECKED, MI_SET_CHECKABLE, MI_SET_ENABLED };

static JSValue js_menuitem_call(JSContext *ctx, JSValueConst this_val, int argc,
                                JSValueConst *argv, int magic)
{
    JsMenuItem *ji = JS_GetOpaque2(ctx, this_val, S.menuitem_class);
    const char *t;
    if (!ji || !get_menu(ctx, ji->menu))
        return JS_EXCEPTION;
    switch (magic) {
    case MI_TEXT:
        t = mgf_menu_item_text(ji->mi);
        return JS_NewString(ctx, t ? t : "");
    case MI_CHECKED:
        return JS_NewBool(ctx, mgf_menu_item_checked(ji->mi));
    case MI_SET_CHECKED:
        mgf_menu_item_set_checkable(ji->mi, 1);
        mgf_menu_item_set_checked(ji->mi, bool_arg(ctx, argc, argv, 0, 1));
        break;
    case MI_SET_CHECKABLE:
        mgf_menu_item_set_checkable(ji->mi, bool_arg(ctx, argc, argv, 0, 1));
        break;
    case MI_SET_ENABLED:
        mgf_menu_item_set_enabled(ji->mi, bool_arg(ctx, argc, argv, 0, 1));
        break;
    }
    return JS_DupValue(ctx, this_val);
}

static const JSCFunctionListEntry menu_funcs[] = {
    JS_CFUNC_MAGIC_DEF("add", 4, js_menu_call, M_ADD),
    JS_CFUNC_MAGIC_DEF("addSubmenu", 2, js_menu_call, M_ADD_SUBMENU),
    JS_CFUNC_MAGIC_DEF("addSeparator", 0, js_menu_call, M_ADD_SEPARATOR),
    JS_CFUNC_MAGIC_DEF("alive", 0, js_menu_call, M_ALIVE),
    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "Menu", JS_PROP_CONFIGURABLE),
};

static const JSCFunctionListEntry menuitem_funcs[] = {
    JS_CFUNC_MAGIC_DEF("text", 0, js_menuitem_call, MI_TEXT),
    JS_CFUNC_MAGIC_DEF("checked", 0, js_menuitem_call, MI_CHECKED),
    JS_CFUNC_MAGIC_DEF("setChecked", 1, js_menuitem_call, MI_SET_CHECKED),
    JS_CFUNC_MAGIC_DEF("setCheckable", 1, js_menuitem_call, MI_SET_CHECKABLE),
    JS_CFUNC_MAGIC_DEF("setEnabled", 1, js_menuitem_call, MI_SET_ENABLED),
    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "MenuItem", JS_PROP_CONFIGURABLE),
};

static JSValue js_item_alive(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    JsTreeItem *ji = JS_GetOpaque2(ctx, this_val, S.item_class);
    if (!ji)
        return JS_EXCEPTION;
    return JS_NewBool(ctx, ji->it != NULL);
}

static JSValue js_item_tree(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    JsTreeItem *ji = JS_GetOpaque2(ctx, this_val, S.item_class);
    if (!ji)
        return JS_EXCEPTION;
    return ji->it && ji->tree->w ? JS_DupValue(ctx, ji->tree->obj) : JS_NULL;
}

static const JSCFunctionListEntry item_funcs[] = {
    JS_CFUNC_DEF("alive", 0, js_item_alive),
    JS_CFUNC_DEF("tree", 0, js_item_tree),
    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "TreeItem", JS_PROP_CONFIGURABLE),
};

/* ---- Ui (a Qt Designer form) methods ------------------------------------ */

enum { U_WIDGET, U_ROOT, U_TITLE, U_GET, U_SET, U_VALUES, U_LOAD_VALUES, U_SAVE_VALUES,
       U_CONNECT, U_ALIVE };

static JSValue js_ui_call(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv,
                          int magic)
{
    JsUi *ju = JS_GetOpaque2(ctx, this_val, S.ui_class);
    Strs st = { ctx };
    const char *s = NULL, *s2 = NULL;
    JsWidget *root;
    JSValue r = JS_UNDEFINED;
    char buf[4096];
    int n;

    if (!ju)
        return JS_EXCEPTION;
    root = ui_root(ju);
    if (magic == U_ALIVE)
        return JS_NewBool(ctx, root != NULL);
    if (!root)
        return JS_ThrowTypeError(ctx, "the form's widgets are destroyed");
    switch (magic) {
    case U_WIDGET:
        if (str_arg(&st, argc, argv, 0, NULL, 0, &s) < 0)
            goto fail;
        r = widget_value(ctx, mgf_ui_widget(ju->ui, s));
        break;
    case U_ROOT:
        r = JS_DupValue(ctx, ju->root);
        break;
    case U_TITLE:
        s = mgf_ui_title(ju->ui);
        r = JS_NewString(ctx, s ? s : "");
        s = NULL;
        break;
    case U_GET:
        if (str_arg(&st, argc, argv, 0, NULL, 0, &s) < 0)
            goto fail;
        r = mgf_ui_get(ju->ui, s, buf, sizeof(buf)) < 0 ? JS_NULL : JS_NewString(ctx, buf);
        break;
    case U_SET:
        if (str_arg(&st, argc, argv, 0, NULL, 0, &s) < 0 ||
            str_arg(&st, argc, argv, 1, "", 0, &s2) < 0)
            goto fail;
        r = JS_NewBool(ctx, mgf_ui_set(ju->ui, s, s2) == 0);
        break;
    case U_VALUES: {
        size_t size = 65536;
        char *all = malloc(size), *line, *next, *eq;
        if (!all) {
            JS_ThrowOutOfMemory(ctx);
            goto fail;
        }
        all[0] = 0;
        n = mgf_ui_values(ju->ui, all, size);
        r = JS_NewObject(ctx);
        for (line = all; n >= 0 && line && *line; line = next) {
            next = strchr(line, '\n');
            if (next)
                *next++ = 0;
            eq = strchr(line, '=');
            if (!eq)
                continue;
            *eq = 0;
            JS_SetPropertyStr(ctx, r, line, JS_NewString(ctx, eq + 1));
        }
        free(all);
        break;
    }
    case U_LOAD_VALUES:
    case U_SAVE_VALUES:
        if (str_arg(&st, argc, argv, 0, NULL, 0, &s) < 0)
            goto fail;
        n = magic == U_LOAD_VALUES ? mgf_ui_load_values(ju->ui, s) : mgf_ui_save_values(ju->ui, s);
        r = JS_NewBool(ctx, n == 0);
        break;
    case U_CONNECT: {
        JSPropertyEnum *props;
        uint32_t nprops, i;
        UiConn *c = NULL;
        int total = 0;
        JSValueConst obj = argc > 0 ? argv[0] : JS_UNDEFINED;
        if (!JS_IsObject(obj)) {
            JS_ThrowTypeError(ctx, "connect: an object of handlers, { on_save_clicked: fn, ... }");
            goto fail;
        }
        if (JS_GetOwnPropertyNames(ctx, &props, &nprops, obj,
                                   JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0)
            goto fail;
        for (i = 0; i <= nprops; i++) {
            JSValue fn = JS_UNDEFINED;
            const char *name = NULL;
            if (i < nprops) {
                fn = JS_GetProperty(ctx, obj, props[i].atom);
                if (JS_IsException(fn))
                    break;
                if (!JS_IsFunction(ctx, fn)) {
                    JS_FreeValue(ctx, fn);
                    continue;
                }
                name = JS_AtomToCString(ctx, props[i].atom);
                if (!name) {
                    JS_FreeValue(ctx, fn);
                    break;
                }
            }
            /* a full table, or the last: connect it */
            if (c && (i == nprops || c->n == UI_TRAMPS)) {
                c->table[c->n].name = NULL;
                c->table[c->n].fn = NULL;
                c->next = root->conns;
                root->conns = c;
                total += mgf_ui_connect(ju->ui, c->table, c);
                c = NULL;
            }
            if (i == nprops)
                break;
            if (!c) {
                c = calloc(1, sizeof(*c));
                if (!c) {
                    JS_FreeCString(ctx, name);
                    JS_FreeValue(ctx, fn);
                    JS_ThrowOutOfMemory(ctx);
                    break;
                }
            }
            c->table[c->n].name = strdup(name);
            c->table[c->n].fn = ui_tramps[c->n];
            c->fns[c->n] = fn;
            c->n++;
            JS_FreeCString(ctx, name);
        }
        JS_FreePropertyEnum(ctx, props, nprops);
        if (c) {                                        /* stopped by an error */
            for (n = 0; n < c->n; n++) {
                JS_FreeValue(ctx, c->fns[n]);
                free((char *)c->table[n].name);
            }
            free(c);
        }
        if (i < nprops || JS_HasException(ctx))
            goto fail;
        r = JS_NewInt32(ctx, total);
        break;
    }
    }
    strs_free(&st);
    return check(ctx, r);
fail:
    strs_free(&st);
    return JS_EXCEPTION;
}

static const JSCFunctionListEntry ui_funcs[] = {
    JS_CFUNC_MAGIC_DEF("widget", 1, js_ui_call, U_WIDGET),
    JS_CFUNC_MAGIC_DEF("root", 0, js_ui_call, U_ROOT),
    JS_CFUNC_MAGIC_DEF("title", 0, js_ui_call, U_TITLE),
    JS_CFUNC_MAGIC_DEF("get", 1, js_ui_call, U_GET),
    JS_CFUNC_MAGIC_DEF("set", 2, js_ui_call, U_SET),
    JS_CFUNC_MAGIC_DEF("values", 0, js_ui_call, U_VALUES),
    JS_CFUNC_MAGIC_DEF("loadValues", 1, js_ui_call, U_LOAD_VALUES),
    JS_CFUNC_MAGIC_DEF("saveValues", 1, js_ui_call, U_SAVE_VALUES),
    JS_CFUNC_MAGIC_DEF("connect", 1, js_ui_call, U_CONNECT),
    JS_CFUNC_MAGIC_DEF("alive", 0, js_ui_call, U_ALIVE),
    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "Ui", JS_PROP_CONFIGURABLE),
};

/* ---- The module's functions --------------------------------------------- */

enum {
    F_WINDOW, F_OFFSCREEN, F_RUN, F_QUIT, F_PROCESS, F_TIMER, F_TIMER_STOP, F_MENU,
    F_DIALOG, F_MESSAGE, F_INPUT, F_OPEN_FILE, F_SAVE_FILE, F_PICK_FOLDER, F_PICK_COLOR,
    F_PICK_FONT, F_UI, F_UI_DIALOG, F_TEXT_WIDTH, F_TEXT_HEIGHT, F_COLOR, F_COMPARE,
    F_POPUP_TOP,
};

static const struct { const char *name; int color; } color_names[] = {
    { "bg", MGF_COLOR_BG }, { "text", MGF_COLOR_TEXT }, { "dim", MGF_COLOR_DIM },
    { "field", MGF_COLOR_FIELD }, { "sel", MGF_COLOR_SEL }, { "onsel", MGF_COLOR_ONSEL },
    { "ink", MGF_COLOR_INK }, { "strip", MGF_COLOR_STRIP }, { "rule", MGF_COLOR_RULE },
    { "primary", MGF_COLOR_PRIMARY }, { "primaryText", MGF_COLOR_PRIMARY_TEXT },
    { "button", MGF_COLOR_BUTTON }, { "buttonText", MGF_COLOR_BUTTON_TEXT },
    { "caret", MGF_COLOR_CARET },
};

static JSValue ui_error(JSContext *ctx)
{
    int line = 0;
    const char *e = mgf_ui_error(&line);
    if (line > 0)
        return JS_ThrowSyntaxError(ctx, "%s (line %d)", e ? e : "the form could not be loaded",
                                   line);
    return JS_ThrowTypeError(ctx, "%s", e ? e : "the form could not be loaded");
}

static JSValue js_mgf_call(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv,
                           int magic)
{
    Strs st = { ctx };
    const char *s = NULL, *s2 = NULL, *s3 = NULL;
    MgfWidget *w = NULL, *o;
    int a = 0, b = 0, c = 0, flags = 0;
    JSValue r = JS_UNDEFINED;
    char path[4096];
    size_t i;

#define INT(i, def, out) if (int_arg(ctx, argc, argv, i, def, out) < 0) goto fail
#define STR(i, def, out) if (str_arg(&st, argc, argv, i, def, 0, out) < 0) goto fail
#define STRN(i, out) if (str_arg(&st, argc, argv, i, NULL, 1, out) < 0) goto fail
#define WIDGET(i, out, nullable) \
    if (get_widget(ctx, i < argc ? argv[i] : JS_UNDEFINED, out, nullable) < 0) goto fail

    switch (magic) {
    case F_WINDOW:
        STR(0, "", &s);
        INT(1, 320, &a);
        INT(2, 240, &b);
        if (argc > 3 && !JS_IsUndefined(argv[3])) {
            STR(3, NULL, &s2);
            flags = (strstr(s2, "resizable") ? MGF_RESIZABLE : 0) |
                    (strstr(s2, "dialog") ? MGF_DIALOG : 0);
        }
        w = mgf_window(s, a, b, flags);
        if (!w) {
            r = JS_ThrowInternalError(ctx, "no window could be opened");
            goto fail;
        }
        r = widget_value(ctx, w);
        break;
    case F_OFFSCREEN:
        INT(0, 320, &a);
        INT(1, 240, &b);
        w = mgf_window_offscreen(a, b);
        if (!w) {
            r = JS_ThrowInternalError(ctx, "no window could be made");
            goto fail;
        }
        r = widget_value(ctx, w);
        break;
    case F_RUN:
        if (loop_enter(ctx, NULL) < 0)
            goto fail;
        a = mgf_run();
        loop_leave();
        r = JS_NewInt32(ctx, a);
        break;
    case F_QUIT:
        INT(0, 0, &a);
        mgf_quit(a);
        break;
    case F_PROCESS:
        INT(0, 0, &a);
        if (loop_enter(ctx, NULL) < 0)
            goto fail;
        a = mgf_process(a);
        loop_leave();
        r = JS_NewBool(ctx, a != 0);
        break;
    case F_TIMER: {
        Timer *t;
        INT(0, 0, &a);
        if (fn_arg(ctx, argc, argv, 1) < 0)
            goto fail;
        t = calloc(1, sizeof(*t));
        if (!t) {
            JS_ThrowOutOfMemory(ctx);
            goto fail;
        }
        t->repeat = bool_arg(ctx, argc, argv, 2, 0);
        t->fn = JS_DupValue(ctx, argv[1]);
        t->id = mgf_timer(a < 0 ? 0 : a, t->repeat, on_timer, t);
        t->next = S.timers;
        S.timers = t;
        r = JS_NewInt32(ctx, t->id);
        break;
    }
    case F_TIMER_STOP:
        INT(0, 0, &a);
        mgf_timer_stop(a);
        timer_free(a);
        break;
    case F_MENU: {
        JsMenu *jm = calloc(1, sizeof(*jm));
        if (!jm) {
            JS_ThrowOutOfMemory(ctx);
            goto fail;
        }
        r = JS_NewObjectClass(ctx, S.menu_class);
        if (JS_IsException(r)) {
            free(jm);
            goto fail;
        }
        jm->m = mgf_menu_new();
        JS_SetOpaque(r, jm);
        break;
    }
    case F_DIALOG:
        WIDGET(0, &o, 0);
        STR(1, "", &s);
        INT(2, 360, &a);
        INT(3, 200, &b);
        w = mgf_dialog(mgf_window_of(o), s, a, b);
        if (!w) {
            r = JS_ThrowInternalError(ctx, "no dialog could be opened");
            goto fail;
        }
        r = widget_value(ctx, w);
        break;
    case F_MESSAGE:
        WIDGET(0, &o, 1);
        STR(1, "info", &s);
        STR(2, "ok", &s2);
        STR(3, "", &s3);
        r = JS_NewBool(ctx, mgf_message(o ? mgf_window_of(o) : NULL, s, s2, s3) == 0);
        break;
    case F_INPUT:
        WIDGET(0, &o, 1);
        STR(1, "", &s);
        STR(2, "", &s2);
        a = mgf_input(o ? mgf_window_of(o) : NULL, s, s2, path, sizeof(path));
        r = a == 0 ? JS_NewString(ctx, path) : JS_NULL;
        break;
    case F_OPEN_FILE:
    case F_SAVE_FILE:
        WIDGET(0, &o, 1);
        STRN(1, &s);
        STRN(2, &s2);
        path[0] = 0;
        if (magic == F_OPEN_FILE)
            a = mgf_open_file(o ? mgf_window_of(o) : NULL, s, s2, path, sizeof(path));
        else
            a = mgf_save_file(o ? mgf_window_of(o) : NULL, s, s2, path, sizeof(path));
        r = a == 0 ? JS_NewString(ctx, path) : JS_NULL;
        break;
    case F_PICK_FOLDER:
        WIDGET(0, &o, 1);
        STRN(1, &s);
        path[0] = 0;
        a = mgf_pick_folder(o ? mgf_window_of(o) : NULL, s, path, sizeof(path));
        r = a == 0 ? JS_NewString(ctx, path) : JS_NULL;
        break;
    case F_PICK_COLOR: {
        uint32_t out = 0;
        WIDGET(0, &o, 1);
        INT(1, 0, &a);
        b = mgf_pick_color(o ? mgf_window_of(o) : NULL, (uint32_t)a, &out);
        r = b == 0 ? JS_NewInt32(ctx, (int32_t)(out & 0xFFFFFF)) : JS_NULL;
        break;
    }
    case F_PICK_FONT:
        WIDGET(0, &o, 1);
        STRN(1, &s);
        path[0] = 0;
        a = mgf_pick_font(o ? mgf_window_of(o) : NULL, s, path, sizeof(path));
        r = a == 0 ? JS_NewString(ctx, path) : JS_NULL;
        break;
    case F_UI: {
        MgfUi *ui;
        WIDGET(0, &o, 0);
        STR(1, NULL, &s);
        ui = mgf_ui_load(o, s);
        if (!ui) {
            r = ui_error(ctx);
            goto fail;
        }
        r = ui_value(ctx, ui);
        break;
    }
    case F_UI_DIALOG: {
        MgfUi *ui = NULL;
        JSValue d, u;
        WIDGET(0, &o, 0);
        STR(1, NULL, &s);
        if (argc > 2 && JS_IsObject(argv[2])) {
            JSValue v = JS_GetPropertyStr(ctx, argv[2], "buttonsEnd");
            if (JS_ToBool(ctx, v))
                flags |= MGF_UI_BUTTONS_END;
            JS_FreeValue(ctx, v);
        }
        w = mgf_ui_dialog(mgf_window_of(o), s, flags, &ui);
        if (!w || !ui) {
            r = ui_error(ctx);
            goto fail;
        }
        d = widget_value(ctx, w);
        if (JS_IsException(d)) {
            r = d;
            goto fail;
        }
        u = ui_value(ctx, ui);
        if (JS_IsException(u)) {
            JS_FreeValue(ctx, d);
            r = u;
            goto fail;
        }
        r = JS_NewArray(ctx);
        JS_SetPropertyUint32(ctx, r, 0, d);
        JS_SetPropertyUint32(ctx, r, 1, u);
        break;
    }
    case F_TEXT_WIDTH:
        STR(0, "", &s);
        r = JS_NewInt32(ctx, mgf_text_width(s));
        break;
    case F_TEXT_HEIGHT:
        r = JS_NewInt32(ctx, mgf_text_height());
        break;
    case F_COLOR:
        STR(0, NULL, &s);
        for (i = 0; i < countof(color_names); i++)
            if (!strcmp(s, color_names[i].name))
                break;
        if (i == countof(color_names)) {
            r = JS_ThrowTypeError(ctx, "no such colour: %s", s);
            goto fail;
        }
        r = JS_NewInt32(ctx, (int32_t)(mgf_color(color_names[i].color) & 0xFFFFFF));
        break;
    case F_COMPARE:
        STR(0, "", &s);
        STR(1, "", &s2);
        c = mgf_compare_natural(s, s2);
        r = JS_NewInt32(ctx, c < 0 ? -1 : c > 0);
        break;
    case F_POPUP_TOP:
        r = widget_value(ctx, mgf_popup_top());
        break;
    }
    strs_free(&st);
    return check(ctx, r);
fail:
    strs_free(&st);
    if (!JS_IsException(r))
        JS_FreeValue(ctx, r);
    return JS_EXCEPTION;
#undef INT
#undef STR
#undef STRN
#undef WIDGET
}

#define FN(name, n, m) JS_CFUNC_MAGIC_DEF(name, n, js_mgf_call, m)

static const JSCFunctionListEntry mgf_funcs[] = {
    FN("window", 4, F_WINDOW), FN("offscreen", 2, F_OFFSCREEN), FN("run", 0, F_RUN),
    FN("quit", 1, F_QUIT), FN("process", 1, F_PROCESS), FN("timer", 3, F_TIMER),
    FN("timerStop", 1, F_TIMER_STOP), FN("menu", 0, F_MENU), FN("dialog", 4, F_DIALOG),
    FN("message", 4, F_MESSAGE), FN("input", 3, F_INPUT), FN("openFile", 3, F_OPEN_FILE),
    FN("saveFile", 3, F_SAVE_FILE), FN("pickFolder", 2, F_PICK_FOLDER),
    FN("pickColor", 2, F_PICK_COLOR), FN("pickFont", 2, F_PICK_FONT), FN("ui", 2, F_UI),
    FN("uiDialog", 3, F_UI_DIALOG), FN("textWidth", 1, F_TEXT_WIDTH),
    FN("textHeight", 0, F_TEXT_HEIGHT), FN("color", 1, F_COLOR),
    FN("compareNatural", 2, F_COMPARE), FN("popupTop", 0, F_POPUP_TOP),
    JS_PROP_INT32_DEF("SIGNAL_USER", MGF_SIGNAL_USER, JS_PROP_ENUMERABLE),
    JS_PROP_STRING_DEF("version", "1.0", JS_PROP_ENUMERABLE),
};

/* ---- The module --------------------------------------------------------- */

static int new_class(JSContext *ctx, JSClassID *id, const char *name, JSClassFinalizer *fin,
                     JSClassGCMark *mark, const JSCFunctionListEntry *funcs, int nfuncs)
{
    JSRuntime *rt = JS_GetRuntime(ctx);
    JSClassDef def = { 0 };
    JSValue proto;
    if (!*id)
        JS_NewClassID(rt, id);
    def.class_name = name;
    def.finalizer = fin;
    def.gc_mark = mark;
    if (!JS_IsRegisteredClass(rt, *id) && JS_NewClass(rt, *id, &def) < 0)
        return -1;
    proto = JS_NewObject(ctx);
    if (JS_IsException(proto))
        return -1;
    JS_SetPropertyFunctionList(ctx, proto, funcs, nfuncs);
    JS_SetClassProto(ctx, *id, proto);
    return 0;
}

static int js_mgf_init(JSContext *ctx, JSModuleDef *m)
{
    if (S.ctx && S.ctx != ctx) {
        JS_ThrowTypeError(ctx, "qjs:mgf: one context only (MGF has one thread)");
        return -1;
    }
    if (!S.ctx) {
        S.ctx = ctx;
        S.pending = JS_UNINITIALIZED;
        if (new_class(ctx, &S.widget_class, "Widget", widget_finalizer, widget_mark,
                      widget_funcs, countof(widget_funcs)) < 0 ||
            new_class(ctx, &S.menu_class, "Menu", menu_finalizer, menu_mark, menu_funcs,
                      countof(menu_funcs)) < 0 ||
            new_class(ctx, &S.menuitem_class, "MenuItem", menuitem_finalizer, menuitem_mark,
                      menuitem_funcs, countof(menuitem_funcs)) < 0 ||
            new_class(ctx, &S.item_class, "TreeItem", item_finalizer, NULL, item_funcs,
                      countof(item_funcs)) < 0 ||
            new_class(ctx, &S.ui_class, "Ui", ui_finalizer, ui_mark, ui_funcs,
                      countof(ui_funcs)) < 0)
            return -1;
    }
    if (!S.inited) {
        mgf_init(0, NULL);
        S.inited = 1;
    }
    return JS_SetModuleExportList(ctx, m, mgf_funcs, countof(mgf_funcs));
}

JSModuleDef *js_init_module_mgf(JSContext *ctx, const char *module_name)
{
    JSModuleDef *m = JS_NewCModule(ctx, module_name, js_mgf_init);
    if (!m)
        return NULL;
    JS_AddModuleExportList(ctx, m, mgf_funcs, countof(mgf_funcs));
    return m;
}
