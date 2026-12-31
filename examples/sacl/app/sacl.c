/* SPDX-License-Identifier: GPL-2.0-only
 *
 * sacl.c - LeptOS SACL's window: the pedals of a board in a row, with knobs
 * to turn and cables between them, and a sound file to hear them with.
 *
 *   sacl [BOARD.saclboard]
 *
 * The widget `row` draws the board. What it shows of a pedal is in `view`,
 * made anew from the board after each change of its pedals.
 */
#include <image.h>
#include <math.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <gfx.h>
#include <mgf.h>

#include "board.h"
#include "draw.h"
#include "midi_in.h"
#include "output.h"
#include "pack.h"
#include "player.h"

const size_t posix_stack_size = 512 * 1024;

#ifndef SHARE
#define SHARE "/apps/sacl/share/sacl"
#define CELL  "/apps/sacl/bin/sacl-cell"
#endif

#define CONTROLS 40
#define GAP      26                     /* between pedals */
#define EDGE     46                     /* left and right: the board's ends */
#define TOP      44                     /* a pedal's name and switch are above it */
#define BACK     0x2b3138
#define LANE     14                     /* between cables */
#define MISSING_W 220
#define MISSING_H 260

enum kind { KNOB, SWITCH, SLIDER, BUTTON, LIGHT, METER, NUMBER, DISPLAY, ENTRY, LOAD, SAVE };
static const char *const kinds[] = { "knob", "switch", "slider", "button", "light", "meter", "number", "display", "entry", "file", "save" };

struct control {
    enum kind kind;
    int x, y, w, h;                     /* its middle, on the face; its size */
    const char *label, *what;           /* what: the setting or value it is for */
    const struct json *sets, *doc;      /* sets: a knob's several settings */
    const struct sacl_param *param;
    float value;                        /* as it is on the screen */
    char text[80];
};

struct view {
    char id[SACL_ID];
    const char *name;                   /* for people */
    const struct sacl_pedal *pedal;
    const struct image *face;
    int x, w, h, on, controls;
    enum sacl_fault fault;
    struct control control[CONTROLS];
};

static struct { const struct sacl_pedal *pedal; struct image *face; } faces[128];
static struct view *view;
static int views, highest;

static MgfWidget *win, *row, *area, *status, *button_play, *place_label, *level, *held_label;
static MgfMenuItem *item_repeat;
static struct sacl_shelf *shelf;
static struct sacl_board *board;
static char file[600], sound_file[600], home[300], own_pedals[400];
static char *kept;                      /* the board's words when it was last saved */

static int chosen = -1, held = -1;      /* pedal and control; -1: none */
static int drag, from_x, from_y, to_x, drag_at;         /* drag: 1 a control, 2 a pedal */
static float drag_from;
static int knob_at = -1, over = -1, over_pedal = -1;    /* the control that keys turn; under the pointer */
static double positions[SACL_BOARD_MOST][CONTROLS];     /* of knobs for several settings, 0 to 1 */

enum act { NEW = 1, OPEN, KEEP, KEEP_AS, INSTALL, QUIT, ADD, TURN, LEFT, RIGHT, CABLES, MIDI, ABOUT, REVIVE, REMOVE, RENAME, SOUND, PLAY, REPEAT, OUTPUT, CARD, HELP };
static void act(enum act a);

/* The board, for one call. */
#define WITH(call) (player_lock(), (call)); player_unlock()

static void say(const char *s) { mgf_statusbar_message(status, s); }

static void tell(const char *what, const char *why)
{
    char s[1000];
    snprintf(s, sizeof s, "%s%s%s", what, why ? ":\n" : "", why ? why : "");
    mgf_message(win, "warning", "ok", s);
}

/* ---- Values ------------------------------------------------------------------ */

static void value_text(const struct sacl_param *p, float v, char *out, size_t size)
{
    if (p->choices) { snprintf(out, size, "%s", p->choices[(int)(v - p->min)]); return; }
    snprintf(out, size, fabsf(v) >= 100 ? "%.0f" : fabsf(v) >= 10 ? "%.1f" : "%.2f", v == 0 ? 0 : v);
    if (strchr(out, '.')) {
        char *e = out + strlen(out);
        while (e[-1] == '0') *--e = 0;
        if (e[-1] == '.') e[-1] = 0;
    }
    if (p->unit && p->unit[0] && strlen(out) + strlen(p->unit) + 2 < size) { strcat(out, " "); strcat(out, p->unit); }
}

static float get(int v, const struct control *c)
{
    float x = 0;
    if (c->sets) return (float)positions[v][c - view[v].control];
    WITH(sacl_board_get(board, view[v].id, c->what, &x));
    return x;
}

static void set_text(int v, const char *what, const char *value)
{
    const char *why;
    char s[300];
    WITH(why = sacl_board_set(board, view[v].id, what, value));
    if (why) { snprintf(s, sizeof s, "%s: %s", view[v].name, why); say(s); }
}

static void put(int v, struct control *c, float x)
{
    char s[40];
    if (c->sets) {
        x = x < 0 ? 0 : x > 1 ? 1 : x;
        positions[v][c - view[v].control] = x;
        for (const struct json *j = c->sets->child; j; j = j->next) {
            const struct json *from = json_get(j, "from"), *to = json_get(j, "to");
            if (!from || !to || !json_words(j, "set")) continue;
            snprintf(s, sizeof s, "%.9g", from->number + (to->number - from->number) * (double)x);
            set_text(v, json_words(j, "set"), s);
        }
        return;
    }
    snprintf(s, sizeof s, "%.9g", (double)x);
    set_text(v, c->what, s);
}

/* ---- What is on the screen --------------------------------------------------------- */

static const struct image *face_of(const struct sacl_pedal *p)
{
    int i = 0, bad;
    while (i < 127 && faces[i].pedal && faces[i].pedal != p) i++;
    if (!faces[i].pedal && p->face) {
        faces[i].pedal = p;
        faces[i].face = image_load_memory(p->face, p->face_size, &bad);
    }
    return faces[i].pedal == p ? faces[i].face : 0;
}

static const struct sacl_param *param_of(const struct sacl_pedal *p, const char *what)
{
    const char *dot = what ? strchr(what, '.') : 0;
    for (uint32_t i = 0; dot && i < p->effects; i++) {
        const size_t n = strlen(p->chain[i].id);
        if (n != (size_t)(dot - what) || strncmp(what, p->chain[i].id, n)) continue;
        for (uint32_t k = 0; k < p->chain[i].fx->param_count; k++)
            if (!strcmp(p->chain[i].fx->params[k].id, dot + 1)) return &p->chain[i].fx->params[k];
    }
    return 0;
}

static int pair(const struct json *o, const char *key, int *a, int *b)
{
    const struct json *l = json_get(o, key), *x = l && l->type == JSON_LIST ? l->child : 0, *y = x ? x->next : 0;
    if (!y || x->type != JSON_NUMBER || y->type != JSON_NUMBER || !(fabs(x->number) < 4000) || !(fabs(y->number) < 4000)) return 0;
    *a = (int)x->number;
    *b = (int)y->number;
    return 1;
}

static void read_controls(struct view *v)
{
    static const int size[][2] = { { 48, 48 }, { 92, 36 }, { 30, 150 }, { 80, 26 }, { 18, 18 }, { 100, 16 }, { 92, 36 }, { 80, 60 }, { 200, 28 }, { 80, 26 }, { 80, 26 } };
    const struct json *list = json_get(v->pedal->doc, "controls");
    int slots = 0;
    for (const struct json *j = list ? list->child : 0; j && v->controls < CONTROLS; j = j->next) {
        struct control *c = &v->control[v->controls];
        const char *type = json_words(j, "type");
        const struct json *sets = json_get(j, "sets");
        int k = 0;
        *c = (struct control){ .doc = j, .label = json_words(j, "label"), .what = json_words(j, "value") };
        while (type && k < 11 && strcmp(kinds[k], type)) k++;
        if (!type || k == 11 || !pair(j, "at", &c->x, &c->y)) continue;
        c->kind = (enum kind)k;
        c->w = size[k][0];
        c->h = size[k][1];
        pair(j, "size", &c->w, &c->h);
        if (!c->what) c->what = json_words(j, "sets");
        if (sets && sets->type == JSON_LIST) c->sets = sets;
        else if (!(c->param = param_of(v->pedal, c->what))) continue;
        slots |= c->kind == SWITCH && c->what && !strncmp(c->what, "looper.slot", 11);
        v->controls++;
    }
    /* The looper's columns are narrow (tools/make_face.py). */
    for (int i = 0; slots && i < v->controls; i++) if (v->control[i].kind == BUTTON || v->control[i].kind == LOAD || v->control[i].kind == SAVE) v->control[i].w = 50;
}

/* What an input hears, and has the cable a lane under the pedals? */
static int hears(int i, uint32_t k, uint32_t *out, int *lane)
{
    int usual, from;
    WITH(from = sacl_board_hears(board, view[i].id, k, out, &usual));
    *lane = from != -2 && (from != i - 1 || *out || k);
    return from;
}

static uint32_t inputs(int i) { return view[i].pedal ? view[i].pedal->ins : SACL_MAX_PORTS; }

static void place_all(void)
{
    uint32_t out;
    int lane, lanes = 0;
    int x = EDGE;
    highest = MISSING_H;
    for (int i = 0; i < views; i++) {
        view[i].x = x;
        x += view[i].w + GAP;
        if (view[i].h > highest) highest = view[i].h;
    }
    for (int i = 0; i < views; i++) for (uint32_t k = 0; k < inputs(i); k++) { hears(i, k, &out, &lane); lanes += lane; }
    const int w = (views ? x - GAP : 700) + EDGE, h = TOP + highest + 16 + LANE * lanes;
    mgf_set_size_hint(row, w, h);
    mgf_set_geometry(row, 0, 0, w, h);  /* (or it stays as high as it was) */
    mgf_layout(win);
}

/* The board's pedals have changed. */
static void renew(const char *choose)
{
    double old[SACL_BOARD_MOST][CONTROLS];
    struct sacl_board_pedal p;
    const int was = views;
    struct view *n = calloc(SACL_BOARD_MOST, sizeof *n);
    if (!n) return;
    char want[SACL_ID] = "";
    snprintf(want, sizeof want, "%s", choose ? choose : chosen >= 0 && chosen < views ? view[chosen].id : "");
    memcpy(old, positions, sizeof old);
    views = 0;
    chosen = held = knob_at = over = over_pedal = -1;
    drag = 0;
    player_lock();
    for (uint32_t i = 0; sacl_board_look(board, i, &p); i++) {
        struct view *v = &n[views++];
        const char *name = p.pedal ? json_words(p.pedal->doc, "name") : p.name;
        snprintf(v->id, sizeof v->id, "%s", p.id);
        v->name = name ? name : p.pedal ? p.pedal->id : "";
        v->pedal = p.pedal;
        v->on = p.on;
        v->fault = p.fault;
        v->w = MISSING_W;
        v->h = MISSING_H;
        if (!strcmp(v->id, want)) chosen = views - 1;
        if (!p.pedal) continue;
        v->face = face_of(p.pedal);
        if (pair(p.pedal->doc, "size", &v->w, &v->h)) {
            v->w = v->w < 80 ? 80 : v->w > 1200 ? 1200 : v->w;
            v->h = v->h < 80 ? 80 : v->h > 900 ? 900 : v->h;
        }
        read_controls(v);
    }
    player_unlock();
    for (int i = 0; i < views; i++) {
        int from = -1;
        for (int k = 0; k < was; k++) if (!strcmp(view[k].id, n[i].id)) from = k;
        for (int k = 0; k < n[i].controls; k++) {
            const struct json *start = json_get(n[i].control[k].doc, "start");
            positions[i][k] = from >= 0 ? old[from][k] : start && start->type == JSON_NUMBER ? start->number : 0;
        }
    }
    if (!n[0].id[0]) chosen = -1;
    free(view);
    view = n;
    place_all();
    mgf_update(row);
}

static uint32_t colour(const char *s, uint32_t otherwise)
{
    char *end;
    if (!s || s[0] != '#' || strlen(s) != 7) return otherwise;
    unsigned long v = strtoul(s + 1, &end, 16);
    return *end ? otherwise : (uint32_t)v;
}

static uint32_t choice_colour(const struct control *c, float value)
{
    const struct json *l = json_get(c->doc, "colours"), *j = l ? l->child : 0;
    for (int i = (int)(value - c->param->min); j && i > 0; i--) j = j->next;
    return colour(j && j->type == JSON_TEXT ? j->text : 0, 0x3a7bb0);
}

static void frame(const struct canvas *cv, float x, float y, float w, float h)
{
    draw_box(cv, x, y, w, 2, 0, 0xf0c040);
    draw_box(cv, x, y + h - 2, w, 2, 0, 0xf0c040);
    draw_box(cv, x, y, 2, h, 0, 0xf0c040);
    draw_box(cv, x + w - 2, y, 2, h, 0, 0xf0c040);
}

static void shapes(const struct canvas *cv, int i)
{
    const struct view *v = &view[i];
    const uint32_t lit = 0x7fd0ff, metal = 0xd9dee2, dark = 0x1b2024;
    for (int k = 0; k < v->controls; k++) {
        const struct control *c = &v->control[k];
        const float x = (float)(v->x + c->x), y = (float)(TOP + c->y), w = (float)c->w, h = (float)c->h;
        const float part = c->sets ? c->value : sacl_param_part(c->param, c->value);
        const int down = i == chosen && k == held;
        if (i == chosen && k == knob_at && mgf_focused(row)) frame(cv, x - w / 2 - 4, y - h / 2 - (c->kind == KNOB ? 10 : 4), w + 8, h + 8);
        switch (c->kind) {
        case KNOB: {
            const float a = (-135 + 270 * part) * 0.017453f, s = sinf(a), o = -cosf(a);
            draw_dot(cv, x, y - 6, 21, dark);
            draw_dot(cv, x, y - 6, 18, down ? 0xffffff : metal);
            draw_line(cv, x + 6 * s, y - 6 + 6 * o, x + 14 * s, y - 6 + 14 * o, 4, dark);
            break;
        }
        case SWITCH: draw_box(cv, x - w / 2 + 3, y - h / 2 + 3, w - 6, h - 6, 7, choice_colour(c, c->value)); break;
        case SLIDER: {
            const float ky = y + h / 2 - 10 - part * (h - 20);
            draw_box(cv, x - 13, ky - 8, 26, 16, 3, down ? 0xffffff : metal);
            draw_box(cv, x - 13, ky - 1, 26, 2, 0, dark);
            break;
        }
        case BUTTON: case LOAD: case SAVE: draw_box(cv, x - w / 2 + 2, y - h / 2 + 2, w - 4, h - 4, 5, down ? 0xffffff : 0x8a97a1); break;
        case LIGHT: draw_dot(cv, x, y, 6, c->value > 0 ? colour(json_words(c->doc, "colour"), 0xffd34d) : 0x343b41); break;
        case METER: {
            const struct json *centre = json_get(c->doc, "centre");
            if (centre && centre->type == JSON_TRUE) draw_box(cv, x + (part - 0.5f) * (w - 8) - 4, y - h / 2 + 1, 8, h - 2, 2, lit);
            else if (part * (w - 4) >= 1) draw_box(cv, x - w / 2 + 2, y - h / 2 + 2, part * (w - 4), h - 4, 2, lit);
            break;
        }
        case DISPLAY: gfx_text(cv->w, (int)x + cv->dx - 4 * 5 * (int)strlen(c->text) / 2, (int)y + cv->dy - 20, c->text, lit, 5); break;
        case NUMBER: case ENTRY: break;
        }
    }
}

static void words(MgfPainter *p, int i)
{
    const struct view *v = &view[i];
    const int th = mgf_text_height();
    for (int k = 0; k < v->controls; k++) {
        const struct control *c = &v->control[k];
        const int x = v->x + c->x, y = TOP + c->y - th / 2;
        const char *s = c->kind == BUTTON || c->kind == LOAD || c->kind == SAVE ? c->label : c->text;
        if (!s || !*s || (c->kind != SWITCH && c->kind != BUTTON && c->kind != LOAD && c->kind != SAVE && c->kind != NUMBER && c->kind != ENTRY)) continue;
        char cut[80];
        snprintf(cut, sizeof cut, "%s", s);
        while (cut[0] && mgf_text_width(cut) > c->w - 6) {      /* at whole letters */
            size_t n = strlen(cut) - 1;
            while (n && (cut[n] & 0xc0) == 0x80) n--;
            cut[n] = 0;
        }
        mgf_paint_text(p, x - mgf_text_width(cut) / 2, y, cut, c->kind == NUMBER ? 0x7fd0ff : c->kind == SWITCH || c->kind == ENTRY ? 0xffffff : 0x101c26);
    }
}

/* From one pedal to the next, or under the pedals along a lane of its own. */
static void cables(const struct canvas *cv)
{
    static const uint32_t colours[] = { 0xe0a030, 0x5fb0e8, 0x7cc86a, 0xd96a8a, 0xb08ae0 };
    const float mid = TOP + 70;
    int lane = 0;
    for (int i = 0; i < views; i++) {
        for (uint32_t k = 0; k < inputs(i); k++) {
            uint32_t out;
            int own;
            const int from = hears(i, k, &out, &own);
            if (from == -2) continue;
            const float x1 = (float)view[i].x, y1 = mid + 26 * (float)k;
            if (!own) {
                const float x0 = from >= 0 ? (float)(view[from].x + view[from].w) : 24;
                draw_line(cv, x0, y1, x1, y1, 4, 0x9fb0bc);
                continue;
            }
            const uint32_t c = colours[lane % 5];
            const float x0 = from >= 0 ? (float)(view[from].x + view[from].w) + 7 + 5 * (float)out : 24, y0 = mid + 26 * (float)out;
            const float y = (float)(TOP + highest + 16 + LANE * lane++), to = x1 - 7 - 5 * (float)k;
            if (from >= 0) draw_line(cv, x0 - 7 - 5 * (float)out, y0, x0, y0, 4, c);
            draw_line(cv, x0, y0, x0, y, 4, c);
            draw_line(cv, x0, y, to, y, 4, c);
            draw_line(cv, to, y, to, y1, 4, c);
            draw_line(cv, to, y1, x1, y1, 4, c);
        }
    }
    if (!views) { draw_line(cv, 24, mid, 676, mid, 4, 0x9fb0bc); return; }
    const float end = (float)(view[views - 1].x + view[views - 1].w);
    draw_line(cv, end, mid, end + EDGE - 22, mid, 4, 0x9fb0bc);
}

static void row_paint(MgfWidget *w, MgfPainter *p)
{
    const int W = mgf_paint_width(p), H = mgf_paint_height(p), th = mgf_text_height();
    struct gfx_window scratch;
    struct canvas cv;
    (void)w;
    mgf_paint_fill(p, 0, 0, W, H, BACK);
    if ((cv.w = mgf_paint_gfx_begin(p, &scratch, &cv.dx, &cv.dy))) {
        cables(&cv);
        for (int i = 0; i < views; i++) {
            const struct view *v = &view[i];
            if (i == chosen) draw_box(&cv, (float)v->x - 4, TOP - 4, (float)v->w + 8, (float)v->h + 8, 24, 0xf0c040);
            if (!v->face) draw_box(&cv, (float)v->x, TOP, (float)v->w, (float)v->h, 20, 0x4a525a);
            draw_box(&cv, (float)v->x + 2, 12, 40, 20, 10, v->on ? 0x3fc66b : 0x5a5f66);
            draw_dot(&cv, (float)v->x + (v->on ? 32 : 12), 22, 8, 0xffffff);
        }
        mgf_paint_gfx_end(p);
    }
    for (int i = 0; i < views; i++) if (view[i].face)
        mgf_paint_rgba(p, view[i].x, TOP, view[i].w, view[i].h, view[i].face->pixels, view[i].face->width, view[i].face->height);
    if ((cv.w = mgf_paint_gfx_begin(p, &scratch, &cv.dx, &cv.dy))) {
        for (int i = 0; i < views; i++) {
            shapes(&cv, i);
            if (view[i].fault != SACL_FINE) draw_box(&cv, (float)view[i].x + 10, TOP + 40, (float)view[i].w - 20, 44, 8, 0xc0282e);
        }
        if (drag == 2) {
            const float x = drag_at < views ? (float)view[drag_at].x - GAP / 2.0f : (float)(view[views - 1].x + view[views - 1].w) + GAP / 2.0f;
            draw_box(&cv, x - 3, TOP - 6, 6, (float)highest + 12, 3, 0xf0c040);
        }
        mgf_paint_gfx_end(p);
    }
    mgf_paint_text(p, 6, TOP + 70 - th - 8, "In", 0xc8d2da);
    if (views) mgf_paint_text(p, view[views - 1].x + view[views - 1].w + 8, TOP + 70 - th - 8, "Out", 0xc8d2da);
    else {
        static const char *const hint[] = { "An empty board: what comes in goes out unchanged.", "Add a pedal: Ctrl+E.   Open a board: Ctrl+O.   Choose a sound file to hear it with: Ctrl+F." };
        for (int i = 0; i < 2; i++) mgf_paint_text(p, 60, TOP + 110 + i * (th + 8), hint[i], 0xe6ecf0);
    }
    for (int i = 0; i < views; i++) {
        const struct view *v = &view[i];
        words(p, i);
        mgf_paint_text(p, v->x + 50, 22 - th / 2, v->id, i == chosen ? 0xf0c040 : 0xe6ecf0);
        if (!v->pedal) {
            mgf_paint_text(p, v->x + 16, TOP + 30, v->name, 0xffffff);
            mgf_paint_text(p, v->x + 16, TOP + 30 + th + 6, "is not installed", 0xc8d2da);
        }
        if (v->fault != SACL_FINE) {
            char s[80];
            snprintf(s, sizeof s, "Muted: %s", sacl_fault_name(v->fault));
            mgf_paint_text(p, v->x + 20, TOP + 43, s, 0xffffff);
            mgf_paint_text(p, v->x + 20, TOP + 43 + th, "Click to try again", 0xffd0d0);
        }
    }
    if ((cv.w = mgf_paint_gfx_begin(p, &scratch, &cv.dx, &cv.dy))) {
        for (int i = 0; i < views; i++) if (!view[i].on) draw_veil(&cv, (float)view[i].x, TOP, (float)view[i].w, (float)view[i].h, 20, BACK, 0.6f);
        mgf_paint_gfx_end(p);
    }
}

static void update_control(int i, const struct control *c)
{
    mgf_update_rect(row, view[i].x + c->x - c->w / 2 - 6, TOP + c->y - c->h / 2 - 12, c->w + 12, c->h + 24);
}

/* A knob for several settings is where they say, if something else than the
   knob has set them: MIDI, or the board's file. */
static void follow(int i, struct control *c)
{
    double *at = &positions[i][c - view[i].control];
    for (const struct json *j = c->sets->child; j; j = j->next) {
        const struct json *from = json_get(j, "from"), *to = json_get(j, "to");
        const struct sacl_param *p = param_of(view[i].pedal, json_words(j, "set"));
        float x = 0;
        if (!from || !to || !p || to->number == from->number) continue;
        WITH(sacl_board_get(board, view[i].id, json_words(j, "set"), &x));
        const double wide = to->number - from->number, near = p->flags & SACL_WHOLE ? 0.501 : fabs(wide) / 2000;
        if (fabs(from->number + wide * *at - (double)x) <= near) return;
        *at = ((double)x - from->number) / wide;
        *at = *at < 0 ? 0 : *at > 1 ? 1 : *at;
        return;
    }
}

/* What a control shows, if it is something else now. */
static void refresh(int all)
{
    struct sacl_board_pedal p;
    for (int i = 0; i < views; i++) {
        struct view *v = &view[i];
        int there;
        WITH(there = sacl_board_look(board, (uint32_t)i, &p));
        if (there && (p.fault != v->fault || p.on != v->on)) { v->fault = p.fault; v->on = p.on; mgf_update(row); }
        for (int k = 0; k < v->controls; k++) {
            struct control *c = &v->control[k];
            char s[sizeof c->text] = "";
            if (c->kind == ENTRY) { WITH(sacl_board_words(board, v->id, c->what, s, sizeof s)); }
            else if (c->kind != BUTTON && c->kind != SAVE && c->kind != LOAD) {
                if (c->sets) follow(i, c);
                float x = get(i, c);
                if (c->param && (c->kind == SWITCH || c->kind == DISPLAY)) value_text(c->param, x, s, sizeof s);
                else if (c->kind == NUMBER) {
                    snprintf(s, sizeof s, fabsf(x) >= 1000 ? "%.0f" : "%.1f", (double)x);
                    if (!strcmp(s, "-0.0")) strcpy(s, "0.0");
                    if (c->param->unit[0] && (!c->label || strcmp(c->label, c->param->unit))) { strncat(s, " ", sizeof s - strlen(s) - 1); strncat(s, c->param->unit, sizeof s - strlen(s) - 1); }
                }
                if (x == c->value && !strcmp(s, c->text) && !all) continue;
                c->value = x;
            } else continue;
            if (strcmp(s, c->text) || c->kind != ENTRY || all) { strcpy(c->text, s); update_control(i, c); }
        }
    }
}

/* ---- The mouse and the keys -------------------------------------------------------------- */

static int pedal_at(int x, int y)
{
    for (int i = 0; i < views; i++) if (x >= view[i].x && x < view[i].x + view[i].w && y >= 0 && y < TOP + view[i].h) return i;
    return -1;
}

static int control_at(int i, int x, int y)
{
    if (i < 0) return -1;
    x -= view[i].x;
    y -= TOP;
    for (int k = 0; k < view[i].controls; k++) {
        const struct control *c = &view[i].control[k];
        if (abs(x - c->x) <= c->w / 2 && abs(y - c->y + (c->kind == KNOB ? 6 : 0)) <= c->h / 2) return k;
    }
    return -1;
}

static int to_turn(const struct control *c) { return c->kind == KNOB || c->kind == SWITCH || c->kind == SLIDER; }
static int to_use(const struct control *c) { return to_turn(c) || c->kind == BUTTON || c->kind == ENTRY || c->kind == LOAD || c->kind == SAVE; }

static void name_it(int i, const struct control *c)     /* in the status bar */
{
    char s[300], t[120] = "";
    if (c->sets) snprintf(t, sizeof t, "%.0f %%", 100 * (double)get(i, c));
    else if (c->kind == LOAD || c->kind == ENTRY) { WITH(sacl_board_words(board, view[i].id, c->what, t, sizeof t)); }
    else if (c->kind != BUTTON && c->kind != SAVE) value_text(c->param, get(i, c), t, sizeof t);
    snprintf(s, sizeof s, "%s - %s%s%s", view[i].name, c->param ? c->param->name : c->label ? c->label : "", t[0] ? ": " : "", t);
    say(s);
}

static void step(int i, struct control *c, int by, int fine)
{
    if (c->sets) put(i, c, get(i, c) + (float)by * (fine ? 0.005f : 0.03f));
    else if (c->kind == SWITCH) {
        int n = (int)(c->param->max - c->param->min) + 1, v = (int)(get(i, c) - c->param->min);
        put(i, c, c->param->min + (float)(((v + by) % n + n) % n));
    } else {
        const float was = get(i, c);
        float now = c->param->flags & SACL_WHOLE ? was + (float)by : sacl_param_at(c->param, sacl_param_part(c->param, was) + (float)by * (fine ? 0.005f : 0.03f));
        put(i, c, now < c->param->min ? c->param->min : now > c->param->max ? c->param->max : now);
    }
    refresh(0);
    name_it(i, c);
}

static void as_at_first(int i, struct control *c)
{
    const struct json *start = json_get(c->doc, "start");
    if (c->sets) put(i, c, start && start->type == JSON_NUMBER ? (float)start->number : 0); else put(i, c, c->param->def);
    refresh(0);
    name_it(i, c);
}

static const char *folder_of(const char *path, char *out, size_t size)
{
    snprintf(out, size, "%s", path);
    char *slash = strrchr(out, '/');
    if (!slash) return home;
    *slash = 0;
    return out;
}

/* A button was pressed and let go. A dialog may run here: `view` can be
   another afterwards. */
static void use(int i, int k)
{
    struct control *c = &view[i].control[k];
    char path[600] = "", now[600] = "", id[SACL_ID], what[80], s[900];
    const char *why;
    strcpy(id, view[i].id);
    snprintf(what, sizeof what, "%s", c->what);
    if (c->kind == BUTTON) { set_text(i, c->what, "1"); refresh(0); return; }
    if (c->kind == ENTRY) {
        WITH(sacl_board_words(board, id, what, now, sizeof now));
        if (mgf_input(win, c->label ? c->label : c->param->name, now, path, sizeof path)) return;
        WITH(why = sacl_board_set(board, id, what, path));
    } else if (c->kind == LOAD) {
        if (mgf_open_file(win, ".wav", *sound_file ? folder_of(sound_file, now, sizeof now) : home, path, sizeof path)) return;
        WITH(why = sacl_board_set(board, id, what, path));
    } else {
        float any = 0;
        WITH(sacl_board_get(board, id, what, &any));
        if (!(any > 0)) { say("There is nothing to save now"); return; }
        if (mgf_save_file(win, ".wav", home, path, sizeof path - 5) || !*path) return;
        const char *dot = strrchr(path, '.');
        if (!dot || strcasecmp(dot, ".wav")) strcat(path, ".wav");
        if (access(path, F_OK) == 0) {
            snprintf(s, sizeof s, "%s is there already. Write over it?", path);
            if (mgf_message(win, "warning", "yesno", s)) return;
        }
        WITH(why = sacl_board_save(board, id, what, path));
        if (!why) { snprintf(s, sizeof s, "Saved: %s", path); say(s); }
    }
    if (why) { snprintf(s, sizeof s, "%s", why); tell("That did not work", s); }
    refresh(1);
}

/* One of many is chosen from a menu, not by going through them: on the way
   from Active to Inactive a looper would begin to record. */
static struct { char id[SACL_ID], what[80]; float first; } choice;

static int of_many(const struct control *c) { return c->kind == SWITCH && c->param->max - c->param->min > 1; }

static void on_choice(MgfMenuItem *item, void *data)
{
    (void)item;
    for (int i = 0; i < views; i++) {
        if (strcmp(view[i].id, choice.id)) continue;
        for (int k = 0; k < view[i].controls; k++) {
            struct control *c = &view[i].control[k];
            if (c->kind != SWITCH || strcmp(c->what, choice.what)) continue;
            put(i, c, choice.first + (float)(intptr_t)data);
            refresh(0);
            name_it(i, c);
            return;
        }
    }
}

static void choose(int i, const struct control *c)
{
    static MgfMenu *m;
    const int now = (int)(get(i, c) - c->param->min), n = (int)(c->param->max - c->param->min) + 1;
    if (m) mgf_menu_free(m);
    m = mgf_menu_new();
    strcpy(choice.id, view[i].id);
    snprintf(choice.what, sizeof choice.what, "%s", c->what);
    choice.first = c->param->min;
    for (int k = 0; k < n; k++) {
        MgfMenuItem *item = mgf_menu_add(m, c->param->choices[k], NULL, on_choice, (void *)(intptr_t)k);
        mgf_menu_item_set_checkable(item, 1);
        mgf_menu_item_set_checked(item, k == now);
    }
    mgf_menu_popup(m, row, view[i].x + c->x - c->w / 2, TOP + c->y + c->h / 2);
}

static int press(const MgfEvent *ev)
{
    static struct timespec before;
    static int bx, by;
    struct timespec now;
    const int i = pedal_at(ev->x, ev->y), k = ev->y >= TOP ? control_at(i, ev->x, ev->y) : -1;
    mgf_set_focus(row);
    clock_gettime(CLOCK_MONOTONIC, &now);
    const int twice = (now.tv_sec - before.tv_sec) * 1000 + (now.tv_nsec - before.tv_nsec) / 1000000 < 400 && abs(ev->x - bx) + abs(ev->y - by) < 5;
    before = now;
    bx = ev->x;
    by = ev->y;
    if (chosen != i) { chosen = i; knob_at = -1; mgf_update(row); }
    if (ev->button != 1 || i < 0) return ev->button == 1;
    from_x = to_x = ev->x;
    from_y = ev->y;
    if (ev->y < TOP - 8) {
        if (ev->x < view[i].x + 46) { act(TURN); return 1; }
    } else if (view[i].fault != SACL_FINE && ev->y >= TOP + 40 && ev->y < TOP + 84) { act(REVIVE); return 1; }
    else if (k >= 0 && to_use(&view[i].control[k])) {
        struct control *c = &view[i].control[k];
        if (knob_at >= 0) mgf_update(row);
        knob_at = k;
        if (twice && (c->kind == KNOB || c->kind == SLIDER)) { as_at_first(i, c); return 1; }
        held = k;
        drag = 1;
        drag_from = c->sets ? get(i, c) : sacl_param_part(c->param, get(i, c));
        update_control(i, c);
        if (c->kind == SLIDER) { put(i, c, sacl_param_at(c->param, (float)(TOP + c->y + c->h / 2 - 10 - ev->y) / (float)(c->h - 20))); refresh(0); }
        name_it(i, c);
        return 1;
    }
    if (knob_at >= 0) { knob_at = -1; mgf_update(row); }
    drag = 3;                           /* the pedal, once it has moved a little */
    return 1;
}

static void move(const MgfEvent *ev)
{
    if (drag == 1 && chosen >= 0 && held >= 0) {
        struct control *c = &view[chosen].control[held];
        if (c->kind == KNOB) {
            const float part = drag_from + (float)(from_y - ev->y + (ev->x - from_x) / 2) / (ev->mods & MGF_MOD_SHIFT ? 1500 : 180);
            put(chosen, c, c->sets ? part : sacl_param_at(c->param, part));
        } else if (c->kind == SLIDER) put(chosen, c, sacl_param_at(c->param, (float)(TOP + c->y + c->h / 2 - 10 - ev->y) / (float)(c->h - 20)));
        else return;
        refresh(0);
        name_it(chosen, c);
        return;
    }
    if (drag == 3 && abs(ev->x - from_x) > 8) drag = 2;
    if (drag == 2) {
        int at = 0;
        while (at < views && ev->x > view[at].x + view[at].w / 2) at++;
        if (at != drag_at || to_x == from_x) mgf_update(row);
        drag_at = at;
        to_x = ev->x;
        return;
    }
    if (drag) return;
    const int i = pedal_at(ev->x, ev->y), k = ev->y >= TOP ? control_at(i, ev->x, ev->y) : -1;
    if (k == over && i == over_pedal) return;
    over = k;
    over_pedal = i;
    if (k >= 0) name_it(i, &view[i].control[k]); else say("");
}

static void release(const MgfEvent *ev)
{
    const int was = drag, k = held;
    drag = 0;
    held = -1;
    if (chosen < 0) return;
    mgf_update(row);
    if (was == 1 && k >= 0) {
        struct control *c = &view[chosen].control[k];
        if (control_at(pedal_at(ev->x, ev->y), ev->x, ev->y) != k || pedal_at(ev->x, ev->y) != chosen) return;
        if (of_many(c)) choose(chosen, c);
        else if (c->kind == SWITCH) step(chosen, c, 1, 0);
        else if (!to_turn(c)) use(chosen, k);
    } else if (was == 2) {
        const char *why;
        char id[SACL_ID];
        const int to = drag_at > chosen ? drag_at - 1 : drag_at;
        strcpy(id, view[chosen].id);
        WITH(why = sacl_board_move(board, id, (uint32_t)to));
        if (why) say(why);
        renew(id);
        refresh(1);
    }
}

static int key(const MgfEvent *ev)
{
    if (!ev->pressed || ev->mods & (MGF_MOD_CTRL | MGF_MOD_ALT)) return 0;
    const int by = ev->scancode == 0x48 || ev->scancode == 0x4D ? 1 : -1, arrow = ev->extended || !ev->ch;
    if (arrow && (ev->scancode == 0x4B || ev->scancode == 0x4D) && views) {     /* the next control, or pedal */
        int i = chosen, k = knob_at;
        if (i < 0) { i = by > 0 ? 0 : views - 1; k = by > 0 ? -1 : view[i].controls; }
        else if (k < 0 && by < 0) k = 0;
        for (;;) {
            k += by;
            if (k < 0 || k >= view[i].controls) {
                if (i + by < 0 || i + by >= views) return 1;
                i += by;
                k = by > 0 ? -1 : view[i].controls;
                continue;
            }
            if (to_use(&view[i].control[k])) break;
        }
        chosen = i;
        knob_at = k;
        const struct control *c = &view[i].control[k];
        mgf_scrollarea_scroll_to(area, view[i].x + c->x - mgf_geometry(area).w / 2, 0);
        mgf_update(row);
        name_it(i, c);
        return 1;
    }
    if (arrow && ev->scancode == 0x53 && chosen >= 0) { act(REMOVE); return 1; }
    if (chosen < 0 || knob_at < 0) return 0;
    struct control *c = &view[chosen].control[knob_at];
    if (arrow && (ev->scancode == 0x48 || ev->scancode == 0x50) && of_many(c)) { choose(chosen, c); return 1; }
    if (arrow && (ev->scancode == 0x48 || ev->scancode == 0x50) && to_turn(c)) { step(chosen, c, by, ev->mods & MGF_MOD_SHIFT); return 1; }
    if (arrow && ev->scancode == 0x47 && to_turn(c)) { as_at_first(chosen, c); return 1; }
    if (ev->ch == ' ' || ev->scancode == 0x1C) {
        if (of_many(c)) choose(chosen, c); else if (c->kind == SWITCH) step(chosen, c, 1, 0); else if (!to_turn(c)) use(chosen, knob_at);
        return 1;
    }
    return 0;
}

static int row_event(MgfWidget *w, const MgfEvent *ev)
{
    (void)w;
    switch (ev->type) {
    case MGF_EV_PRESS: return press(ev);
    case MGF_EV_MOVE: move(ev); return 1;
    case MGF_EV_RELEASE: if (ev->button == 1) release(ev); return 1;
    case MGF_EV_LEAVE: over = over_pedal = -1; return 1;
    case MGF_EV_FOCUS_IN: case MGF_EV_FOCUS_OUT: mgf_update(row); return 1;
    case MGF_EV_WHEEL: {
        const int i = pedal_at(ev->x, ev->y), k = ev->y >= TOP ? control_at(i, ev->x, ev->y) : -1;
        int x, y;
        if (k >= 0 && to_turn(&view[i].control[k]) && !of_many(&view[i].control[k]) && !drag) { step(i, &view[i].control[k], -ev->wheel, ev->mods & MGF_MOD_SHIFT); return 1; }
        mgf_scrollarea_offset(area, &x, &y);
        mgf_scrollarea_scroll_to(area, x + ev->wheel * 80, y);
        return 1;
    }
    case MGF_EV_KEY: return key(ev);
    }
    return 0;
}

static void row_init(MgfWidget *w) { mgf_set_flags(w, MGF_FOCUSABLE, 1); }
static const MgfClass row_class = { .name = "pedals", .init = row_init, .paint = row_paint, .event = row_event };

/* ---- Boards ------------------------------------------------------------------------------- */

static char *text_now(void) { char *s; WITH(s = sacl_board_text(board)); return s; }

static void remember(void) { free(kept); kept = text_now(); }

/* May what is there go? */
static int may_go(void)
{
    char *now = text_now(), s[300];
    const int changed = !now || !kept || strcmp(now, kept);
    free(now);
    for (int i = 0; i < views; i++) {
        int unsaved;
        WITH(unsaved = sacl_board_unsaved(board, view[i].id));
        if (!unsaved) continue;
        snprintf(s, sizeof s, "\"%s\" has recordings that are not saved, and a board does not keep them. Go on without them?", view[i].id);
        if (mgf_message(win, "warning", "yesno", s)) return 0;
    }
    return !changed || !mgf_message(win, "warning", "yesno", "This board has changes that are not saved. Go on without them?");
}

static void open_text(const char *text, size_t size, const char *path)
{
    char s[700], why[400] = "";
    const char *w;
    WITH(w = sacl_board_open(board, text, size));
    if (w) snprintf(why, sizeof why, "%s", w);
    chosen = -1;
    renew(0);
    refresh(1);
    if (*why) { tell("This board cannot be opened", why); return; }
    snprintf(file, sizeof file, "%s", path);
    remember();
    player_lock();
    snprintf(s, sizeof s, "Board: %s", sacl_board_name(board));
    player_unlock();
    say(s);
    if (player_words(why, sizeof why)) tell("Something in this board was left out", why);
}

static void open_board(const char *path)
{
    size_t size;
    const char *why;
    unsigned char *text = file_read(path, 1 << 20, &size, &why);
    if (!text) { tell(path, why); return; }
    open_text((char *)text, size, path);
    free(text);
}

static void new_board(void)
{
    static const char empty[] = "{\"format\": 1, \"kind\": \"board\", \"name\": \"Board\", \"pedals\": []}";
    open_text(empty, sizeof empty - 1, "");
    say("");
}

/* Whole, or as it was. */
static int write_whole(const char *path, const void *data, size_t size)
{
    char part[700];
    snprintf(part, sizeof part, "%s.part", path);
    FILE *f = fopen(part, "wb");
    if (!f) return -1;
    int bad = fwrite(data, 1, size, f) != size;
    bad |= fclose(f) != 0;
    if (!bad && rename(part, path) == 0) return 0;
    remove(part);
    return -1;
}

static void save_board(int as)
{
    char path[600], s[700];
    snprintf(path, sizeof path, "%s", file);
    if (as || !*path) {
        if (mgf_save_file(win, ".saclboard", *file ? folder_of(file, s, sizeof s) : home, path, sizeof path - 12) || !*path) return;
        const char *dot = strrchr(path, '.');
        if (!dot || strcmp(dot, ".saclboard")) strcat(path, ".saclboard");
        if (strcmp(path, file) && access(path, F_OK) == 0) {
            snprintf(s, sizeof s, "%s is there already. Write over it?", path);
            if (mgf_message(win, "warning", "yesno", s)) return;
        }
        int unnamed;
        WITH(unnamed = !strcmp(sacl_board_name(board), "Board"));
        if (unnamed) {                  /* it is called as its file is */
            const char *base = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
            snprintf(s, sizeof s, "%.*s", (int)(strrchr(base, '.') - base), base);
            WITH(sacl_board_rename(board, s));
        }
    }
    char *text = text_now();
    if (!text || write_whole(path, text, strlen(text))) tell(path, "It cannot be written");
    else {
        snprintf(file, sizeof file, "%s", path);
        free(kept);
        kept = strdup(text);
        snprintf(s, sizeof s, "Saved: %s", path);
        say(s);
    }
    free(text);
}

/* ---- The output -------------------------------------------------------------------------------- */

static struct sacl_output output;
static char output_file[400];
static struct { MgfWidget *volume, *volume_label, *protect, *combo[3], *note; } out_;

static const float highest_dB[] = { 0, -1, -3, -6, -12, -18, -24 }, average_dB[] = { 0, -3, -6, -9, -12, -18, -24, -30 }, cut_Hz[] = { 0, 20, 30, 40, 60, 80, 100, 150 };
static const struct { const char *label, *unit, *none; const float *at; int count; } picks[3] = {
    { "Highest level:", "dB", 0, highest_dB, 7 },
    { "Long-term level:", "dB", "No limit", average_dB, 8 },
    { "Low cut:", "Hz", "None", cut_Hz, 8 },
};
static float *picked(struct sacl_output *o, int i) { return i == 0 ? &o->highest : i == 1 ? &o->average : &o->low_cut; }

static void show_output(void)
{
    char s[40];
    mgf_set_value(out_.volume, (int)output.volume);
    if (output.volume <= -60) strcpy(s, "silent"); else snprintf(s, sizeof s, "%.0f dB", (double)output.volume);
    mgf_set_text(out_.volume_label, s);
    mgf_set_checked(out_.protect, output.protect);
    for (int i = 0; i < 3; i++) {
        int best = 0;                   /* (the file may have one between these) */
        for (int k = 1; k < picks[i].count; k++) if (fabsf(picks[i].at[k] - *picked(&output, i)) < fabsf(picks[i].at[best] - *picked(&output, i))) best = k;
        mgf_combo_set_current(out_.combo[i], best);
        mgf_set_enabled(out_.combo[i], output.protect);
    }
    mgf_set_text(out_.note, output.protect ? "SACL does not know your speakers: these are limits for its own sound, before the amplifier."
                                           : "Off: a pedal gone wrong can now harm your speakers and your ears.");
}

/* Heard at once, while the dialog is open. */
static void on_volume(MgfWidget *w, void *data) { (void)data; if ((int)output.volume == mgf_value(w)) return; output.volume = (float)mgf_value(w); player_output(&output); show_output(); }
static void on_protect(MgfWidget *w, void *data) { (void)data; if (output.protect == mgf_checked(w)) return; output.protect = mgf_checked(w); player_output(&output); show_output(); }
static void on_pick(MgfWidget *w, void *data)
{
    const int i = (int)(intptr_t)data, k = mgf_combo_current(w);
    if (k < 0) return;
    *picked(&output, i) = picks[i].at[k];
    player_output(&output);
}
static void on_first(MgfWidget *w, void *data) { (void)w; (void)data; output = (struct sacl_output)SACL_OUTPUT_FIRST; player_output(&output); show_output(); }

static void output_dialog(void)
{
    const struct sacl_output before = output;
    const char *why = 0;
    char s[40];
    MgfWidget *d = mgf_dialog(win, "Output", 460, 320);
    if (!d) return;
    MgfWidget *col = mgf_vbox(d), *form = mgf_form(col), *line = mgf_hbox(form);
    out_.volume = mgf_slider(line, -60, 0, (int)output.volume, 0);
    mgf_set_stretch(out_.volume, 1);
    out_.volume_label = mgf_label(line, "");
    mgf_set_size_hint(out_.volume_label, 60, -1);
    mgf_form_row(form, "Volume:", line);
    out_.protect = mgf_checkbox(form, "Protect the speakers", output.protect);
    mgf_form_row(form, "", out_.protect);
    for (int i = 0; i < 3; i++) {
        MgfWidget *c = out_.combo[i] = mgf_combobox(form);
        for (int k = 0; k < picks[i].count; k++) {
            if (!k && picks[i].none) strcpy(s, picks[i].none); else snprintf(s, sizeof s, "%.0f %s", (double)picks[i].at[k], picks[i].unit);
            mgf_combo_add(c, s);
        }
        mgf_form_row(form, picks[i].label, c);
    }
    out_.note = mgf_label(col, "");
    mgf_label_set_wrap(out_.note, 3);
    MgfWidget *again = mgf_button(col, "Reset to defaults");
    show_output();
    mgf_on(out_.volume, MGF_CHANGED, on_volume, 0);
    mgf_on(out_.protect, MGF_CHANGED, on_protect, 0);
    for (int i = 0; i < 3; i++) mgf_on(out_.combo[i], MGF_CHANGED, on_pick, (void *)(intptr_t)i);
    mgf_on(again, MGF_CLICKED, on_first, 0);
    mgf_dialog_buttons(d, col, MGF_OK | MGF_CANCEL);
    mgf_set_focus(out_.volume);
    const int ok = mgf_dialog_run(d);
    mgf_close(d);
    if (!ok) { output = before; player_output(&output); return; }
    if (memcmp(&output, &before, sizeof output) && (why = output_save(output_file, &output))) tell("They hold until SACL ends", why);
}

/* ---- A sound card ----------------------------------------------------------------------------- */

static struct player_card card = { CARD_PROGRAMS, 1 };      /* as last asked for */
static int is_card;
static struct { MgfWidget *on, *from, *heard, *note; } card_;

static void show_card(MgfWidget *w, void *data)
{
    (void)w; (void)data;
    const int on = mgf_checked(card_.on), from = mgf_combo_current(card_.from), heard = mgf_checked(card_.heard);
    mgf_set_enabled(card_.from, on);
    mgf_set_enabled(card_.heard, on);
    mgf_set_text(card_.note, !on ? "Now only a sound file goes through the pedals."
                 : from == CARD_MICROPHONE && heard ? "Use headphones: a microphone near the speakers howls."
                 : from == CARD_LINKS ? "Link it in Settings, Sound Links. Its first two outputs come from the pedals, the others are the sound as it came in."
                 : heard ? "All that you hear goes through the pedals. The sound file is played with it."
                 : "Record it from SACL, or link it in Settings, Sound Links. What programs play is heard as before.");
}

static void card_dialog(void)
{
    MgfWidget *d = mgf_dialog(win, "Sound Card", 460, 225);
    if (!d) return;
    MgfWidget *col = mgf_vbox(d);
    card_.on = mgf_checkbox(col, "SACL is a sound card for other programs", is_card);
    MgfWidget *form = mgf_form(col);
    card_.from = mgf_combobox(form);
    mgf_combo_add(card_.from, "What programs play");
    mgf_combo_add(card_.from, "The microphone");
    mgf_combo_add(card_.from, "Only what I link to it");
    mgf_combo_set_current(card_.from, card.from);
    mgf_form_row(form, "Through the pedals:", card_.from);
    card_.heard = mgf_checkbox(form, "Heard on the speakers", card.heard);
    mgf_form_row(form, "", card_.heard);
    card_.note = mgf_label(col, "");
    mgf_label_set_wrap(card_.note, 3);
    show_card(0, 0);
    mgf_on(card_.on, MGF_CHANGED, show_card, 0);
    mgf_on(card_.from, MGF_CHANGED, show_card, 0);
    mgf_on(card_.heard, MGF_CHANGED, show_card, 0);
    mgf_dialog_buttons(d, col, MGF_OK | MGF_CANCEL);
    mgf_set_focus(card_.on);
    const int ok = mgf_dialog_run(d), on = mgf_checked(card_.on);
    const struct player_card c = { (enum card_from)mgf_combo_current(card_.from), mgf_checked(card_.heard) };
    mgf_close(d);
    if (!ok || (on == is_card && (!on || (c.from == card.from && c.heard == card.heard)))) return;
    card = c;
    const char *why = player_card(on ? &card : 0);
    is_card = on && !why;
    if (why) tell("SACL cannot be a sound card", why);
    else say(on ? "SACL is a sound card now, until it ends" : "SACL is no sound card any more");
}

/* ---- Pedals ----------------------------------------------------------------------------------- */

struct offer { MgfWidget *list; char id[256][SACL_ID]; char about[256][200]; int count; };

static void offer(void *user, const char *id, const struct json *doc)
{
    struct offer *o = user;
    const char *name = json_words(doc, "name"), *about = json_words(doc, "description");
    if (o->count == 256) return;
    strcpy(o->id[o->count], id);
    snprintf(o->about[o->count], sizeof o->about[0], "%s", about ? about : "");
    const int at = mgf_list_add(o->list, name ? name : id);
    mgf_list_set_data(o->list, at, (void *)(intptr_t)++o->count);
}

static MgfWidget *about_label;
static void on_offer(MgfWidget *w, void *data)
{
    const struct offer *o = data;
    const int at = mgf_list_current(w);
    mgf_set_text(about_label, at < 0 ? "" : o->about[(intptr_t)mgf_list_data(w, at) - 1]);
}
static void on_offer_taken(MgfWidget *w, void *data) { (void)data; mgf_dialog_done(mgf_window_of(w), 1); }

static void add_pedal(void)
{
    MgfWidget *d = mgf_dialog(win, "Add a pedal", 460, 420);
    struct offer *o = calloc(1, sizeof *o);
    if (!d || !o) { free(o); return; }
    MgfWidget *col = mgf_vbox(d);
    o->list = mgf_listbox(col);
    mgf_set_stretch(o->list, 1);
    about_label = mgf_label(col, "");
    mgf_label_set_wrap(about_label, 4);
    mgf_on(o->list, MGF_CHANGED, on_offer, o);
    mgf_on(o->list, MGF_ACTIVATED, on_offer_taken, 0);
    WITH(sacl_shelf_each(shelf, offer, o));
    mgf_list_sort(o->list, 0, 0);
    mgf_list_set_current(o->list, 0);
    on_offer(o->list, o);
    mgf_dialog_buttons(d, col, MGF_OK | MGF_CANCEL);
    mgf_set_focus(o->list);
    const int ok = mgf_dialog_run(d), at = mgf_list_current(o->list);
    char id[SACL_ID] = "", own[SACL_ID] = "", why[400] = "";
    if (ok && at >= 0) strcpy(id, o->id[(intptr_t)mgf_list_data(o->list, at) - 1]);
    mgf_close(d);
    free(o);
    if (!*id) return;
    const uint32_t place = chosen >= 0 ? (uint32_t)chosen + 1 : (uint32_t)views;
    struct sacl_board_pedal p;
    player_lock();
    const char *w = sacl_board_add(board, id, 0, place);
    if (w) snprintf(why, sizeof why, "%s", w);
    else if (sacl_board_look(board, place, &p)) strcpy(own, p.id);
    player_unlock();
    if (*why) { tell("It cannot be added", why); return; }
    renew(own);
    refresh(1);
    if (chosen >= 0) mgf_scrollarea_scroll_to(area, view[chosen].x - 60, 0);
}

static void remove_pedal(void)
{
    char s[300];
    const char *why;
    int unsaved;
    if (chosen < 0) return;
    WITH(unsaved = sacl_board_unsaved(board, view[chosen].id));
    if (unsaved) {
        snprintf(s, sizeof s, "\"%s\" has recordings that are not saved. Remove it?", view[chosen].id);
        if (mgf_message(win, "warning", "yesno", s)) return;
    }
    WITH(why = sacl_board_remove(board, view[chosen].id));
    if (why) { say(why); return; }
    const int at = chosen;
    renew("");
    chosen = at < views ? at : views - 1;
    refresh(1);
}

static void move_pedal(int by)
{
    char id[SACL_ID], why[300] = "";
    if (chosen < 0 || chosen + by < 0 || chosen + by >= views) return;
    strcpy(id, view[chosen].id);
    player_lock();
    const char *w = sacl_board_move(board, id, (uint32_t)(chosen + by));
    if (w) snprintf(why, sizeof why, "%s", w);
    player_unlock();
    renew(id);
    refresh(1);
    if (*why) say(why);
}

static void cable_dialog(void)
{
    MgfWidget *d, *col, *form, *combo[SACL_MAX_PORTS] = { 0 };
    static char source[SACL_BOARD_MOST * SACL_MAX_PORTS + 2][SACL_ID + 12];
    char s[120], id[SACL_ID], why[300] = "";
    int count = 0, now[SACL_MAX_PORTS];
    if (chosen < 0) return;
    const uint32_t ins = view[chosen].pedal ? view[chosen].pedal->ins : 1;
    strcpy(id, view[chosen].id);
    if (!(d = mgf_dialog(win, "Cables", 460, 120 + 40 * (int)ins))) return;
    col = mgf_vbox(d);
    form = mgf_form(col);
    mgf_set_stretch(form, 1);
    for (uint32_t k = 0; k < ins; k++) {
        uint32_t out;
        int usual, from;
        combo[k] = mgf_combobox(form);
        mgf_combo_add(combo[k], "Nothing");
        mgf_combo_add(combo[k], "What comes into the board");
        source[0][0] = 0;
        strcpy(source[1], "input");
        count = 2;
        WITH(from = sacl_board_hears(board, id, k, &out, &usual));
        now[k] = from == -2 ? 0 : 1;
        for (int i = 0; i < chosen; i++) {
            const uint32_t outs = view[i].pedal ? view[i].pedal->outs : 1;
            for (uint32_t o = 0; o < outs; o++) {
                if (outs > 1) snprintf(s, sizeof s, "%s, output %u", view[i].id, o + 1); else snprintf(s, sizeof s, "%s", view[i].id);
                mgf_combo_add(combo[k], s);
                if (from == i && out == o) now[k] = count;
                snprintf(source[count++], sizeof source[0], "%s:%u", view[i].id, o + 1);
            }
        }
        mgf_combo_set_current(combo[k], now[k]);
        snprintf(s, sizeof s, ins > 1 ? "Input %u hears:" : "Its input hears:", k + 1);
        mgf_form_row(form, s, combo[k]);
    }
    mgf_dialog_buttons(d, col, MGF_OK | MGF_CANCEL);
    mgf_set_focus(combo[0]);
    const int ok = mgf_dialog_run(d);
    for (uint32_t k = 0; ok && k < ins; k++) {
        const int c = mgf_combo_current(combo[k]);
        if (c < 0 || c == now[k]) continue;
        player_lock();
        const char *w = sacl_board_cable(board, id, k, c ? source[c] : 0);
        if (w) snprintf(why, sizeof why, "%s", w);
        player_unlock();
    }
    mgf_close(d);
    place_all();
    mgf_update(row);
    if (*why) tell("That cable cannot be", why);
}

/* ---- MIDI --------------------------------------------------------------------------------------- */

static struct {
    MgfWidget *what, *now, *any, *hold, *remove, *devices;
    int control[CONTROLS + 1], count;   /* what the list has: controls; -1: the pedal's switch */
    int fresh;                          /* the dialog has just opened */
} midi;

static const struct control *midi_control(void) { const int k = midi.control[mgf_combo_current(midi.what)]; return k < 0 ? 0 : &view[chosen].control[k]; }
/* The setting a control's links are found by: the first of several. */
static const char *midi_set(const struct control *c) { const char *s = !c ? "" : c->sets ? json_words(c->sets->child, "set") : c->what; return s ? s : ""; }

static void link_words(const struct sacl_link *l, char *out, size_t size)
{
    static const char *const kind[] = { "Control", "Key", "Program", "Pitch wheel" };
    char channel[24] = "any channel", number[8] = "";
    if (l->channel) snprintf(channel, sizeof channel, "channel %d", l->channel);
    if (l->from != SACL_LINK_BEND) snprintf(number, sizeof number, " %d", l->number);
    snprintf(out, size, "%s%s, %s", kind[l->from], number, channel);
}

static int linked(const struct control *c, struct sacl_link *l) { int n; WITH(n = (int)sacl_board_links(board, view[chosen].id, midi_set(c), l, 1)); return n; }

/* Chosen in the list: waits for a knob or key, if it has none yet. */
static void show_link(void)
{
    char s[120] = "Not linked: turn a knob or press a key now";
    struct sacl_link l;
    const struct control *c = midi_control();
    const int is = linked(c, &l), choices = !c || (!c->sets && c->param->choices);
    if (is) link_words(&l, s, sizeof s);
    mgf_set_text(midi.now, s);
    mgf_set_checked(midi.any, is && !l.channel);
    mgf_set_checked(midi.hold, is && l.hold);
    mgf_set_enabled(midi.any, is);
    mgf_set_enabled(midi.hold, is && choices && l.from != SACL_LINK_BEND && l.from != SACL_LINK_PROGRAM);
    mgf_set_enabled(midi.remove, is);
    midi_in_learn(!is);
}

/* Links the control, with what else a control for it needs. */
static const char *link_it(const struct control *c, struct sacl_link l)
{
    const char *why = 0;
    static char words[200];
    strcpy(l.id, view[chosen].id);
    player_lock();
    for (const struct json *j = c && c->sets ? c->sets->child : 0; j; j = j->next) sacl_board_unlink(board, l.id, json_words(j, "set") ? json_words(j, "set") : "?");
    sacl_board_unlink(board, l.id, midi_set(c));
    if (c && c->sets) {
        for (const struct json *j = c->sets->child; j && !why; j = j->next) {
            const struct json *from = json_get(j, "from"), *to = json_get(j, "to");
            if (!from || !to || !json_words(j, "set")) continue;
            snprintf(l.what, sizeof l.what, "%s", json_words(j, "set"));
            l.part = l.hold = 1;
            l.low = (float)from->number;
            l.high = (float)to->number;
            why = sacl_board_link(board, &l);
        }
    } else {
        snprintf(l.what, sizeof l.what, "%s", midi_set(c));
        /* A recording switch: Recording, Active, Inactive. */
        if (c && c->param->flags & SACL_LIVE && c->param->max - c->param->min > 1) l.step = -1;
        why = sacl_board_link(board, &l);
    }
    if (why) snprintf(words, sizeof words, "%s", why);
    player_unlock();
    return why ? words : 0;
}

static void on_midi_what(MgfWidget *w, void *data) { (void)w; (void)data; show_link(); }
static void on_midi_how(MgfWidget *w, void *data)
{
    struct sacl_link l;
    (void)w; (void)data;
    if (!linked(midi_control(), &l) || (l.hold == mgf_checked(midi.hold) && (l.channel == 0) == mgf_checked(midi.any))) return;
    static int channel;                 /* the one it had */
    if (l.channel) channel = l.channel;
    l.channel = mgf_checked(midi.any) ? 0 : channel ? channel : 1;
    l.hold = mgf_checked(midi.hold);
    link_it(midi_control(), l);
    show_link();
}
static void on_midi_remove(MgfWidget *w, void *data)
{
    const struct control *c = midi_control();
    (void)w; (void)data;
    player_lock();
    for (const struct json *j = c && c->sets ? c->sets->child : 0; j; j = j->next) if (json_words(j, "set")) sacl_board_unlink(board, view[chosen].id, json_words(j, "set"));
    sacl_board_unlink(board, view[chosen].id, midi_set(c));
    player_unlock();
    show_link();
}

static void midi_tick(void *unused)
{
    static char told[300];
    char names[260], s[300];
    struct sacl_link l;
    (void)unused;
    if (midi_in_names(names, sizeof names)) snprintf(s, sizeof s, "Listening to: %s", names); else strcpy(s, "There is no MIDI device. One that is put in now is found.");
    if (strcmp(s, told) || midi.fresh) { strcpy(told, s); mgf_set_text(midi.devices, s); midi.fresh = 0; }
    if (!midi_in_learnt(&l)) return;
    const char *why = link_it(midi_control(), l);
    show_link();
    if (why) { snprintf(s, sizeof s, "Not that one: %s", why); mgf_set_text(midi.now, s); }
}

static void midi_dialog(void)
{
    char s[200];
    if (!view[chosen].pedal) { say("This pedal is not installed"); return; }
    MgfWidget *d = mgf_dialog(win, "MIDI", 460, 250);
    if (!d) return;
    const struct view *v = &view[chosen];
    int at = 0;
    MgfWidget *col = mgf_vbox(d), *form = mgf_form(col);
    midi.what = mgf_combobox(form);
    midi.count = 0;
    snprintf(s, sizeof s, "%s, on and off", v->name);
    mgf_combo_add(midi.what, s);
    midi.control[midi.count++] = -1;
    for (int k = 0; k < v->controls; k++) {
        const struct control *c = &v->control[k];
        if ((!to_turn(c) && c->kind != BUTTON) || !*midi_set(c)) continue;
        snprintf(s, sizeof s, "%s", c->param ? c->param->name : c->label ? c->label : midi_set(c));
        if (k == knob_at) at = midi.count;
        mgf_combo_add(midi.what, s);
        midi.control[midi.count++] = k;
    }
    mgf_combo_set_current(midi.what, at);
    mgf_form_row(form, "What to turn:", midi.what);
    midi.now = mgf_label(form, "");
    mgf_form_row(form, "MIDI:", midi.now);
    midi.any = mgf_checkbox(form, "On any channel", 0);
    mgf_form_row(form, "", midi.any);
    midi.hold = mgf_checkbox(form, "Only while it is held down", 0);
    mgf_form_row(form, "", midi.hold);
    midi.remove = mgf_button(form, "Remove the link");
    mgf_form_row(form, "", midi.remove);
    midi.devices = mgf_label(col, "");
    mgf_label_set_wrap(midi.devices, 2);
    midi.fresh = 1;
    midi_tick(0);
    show_link();
    mgf_on(midi.what, MGF_CHANGED, on_midi_what, 0);
    mgf_on(midi.any, MGF_CHANGED, on_midi_how, 0);
    mgf_on(midi.hold, MGF_CHANGED, on_midi_how, 0);
    mgf_on(midi.remove, MGF_CLICKED, on_midi_remove, 0);
    MgfWidget *line = mgf_hbox(col), *close;        /* (what was linked, is: there is nothing to cancel) */
    mgf_spacer(line);
    close = mgf_button(line, "Close");
    mgf_button_set_default(close, 1);
    mgf_button_set_cancel(close, 1);
    mgf_on(close, MGF_CLICKED, on_offer_taken, 0);
    mgf_set_focus(midi.what);
    const int timer = mgf_timer(50, 1, midi_tick, 0);
    mgf_dialog_run(d);
    mgf_timer_stop(timer);
    midi_in_learn(0);
    mgf_close(d);
}

static void about_pedal(void)
{
    char s[1200];
    if (chosen < 0) return;
    const struct view *v = &view[chosen];
    if (!v->pedal) snprintf(s, sizeof s, "%s\n\nThis pedal is not installed. The sound passes it, and its settings are kept.", v->name);
    else {
        const char *about = json_words(v->pedal->doc, "description"), *author = json_words(v->pedal->doc, "author"), *licence = json_words(v->pedal->doc, "licence");
        struct sacl_board_pedal p = { 0 };
        WITH(sacl_board_look(board, (uint32_t)chosen, &p));
        snprintf(s, sizeof s, "%s %s\n%s\n\nBy %s, licence %s\nIt needs %.1f %% of the time there is", v->name, v->pedal->version, about ? about : "",
                 author ? author : "?", licence ? licence : "?", 100 * (double)p.load);
    }
    mgf_message(win, "info", "ok", s);
}

static void install(void)
{
    char path[600], to[800], s[1400];
    const char *why, *id;
    size_t size;
    if (mgf_open_file(win, ".saclpedal", home, path, sizeof path)) return;
    struct json *doc = sacl_pack_about(path, &why);
    if (!doc) { tell(path, why); return; }
    id = json_words(doc, "id");
    const char *name = json_words(doc, "name"), *author = json_words(doc, "author"), *licence = json_words(doc, "licence");
    snprintf(s, sizeof s, "Install \"%.100s\", by %.100s, licence %.60s?\n\nA pedal is a program: it can do all that you can do on this computer. Install only what you trust.",
             name ? name : id, author ? author : "nobody named", licence ? licence : "none named");
    snprintf(to, sizeof to, "%s/%s.saclpedal", own_pedals, id);
    json_free(doc);
    if (mgf_message(win, "warning", "yesno", s)) return;
    if (access(to, F_OK) == 0 && mgf_message(win, "warning", "yesno", "You have a pedal of that name already. Put this one in its place? It is used from the next start on.")) return;
    unsigned char *data = file_read(path, 64 << 20, &size, &why);
    if (!data) { tell(path, why); return; }
    const int bad = write_whole(to, data, size);
    free(data);
    if (bad) tell(to, "It cannot be written"); else say("Installed: Pedal, Add shows it");
}

/* ---- The sound ----------------------------------------------------------------------------------- */

static void choose_sound(void)
{
    char path[600], s[800], start[600];
    if (mgf_open_file(win, ".wav", *sound_file ? folder_of(sound_file, start, sizeof start) : home, path, sizeof path)) return;
    say("Reading...");
    mgf_repaint(win);
    const char *why = player_load(path);
    if (why) { say(""); tell(path, why); return; }
    snprintf(sound_file, sizeof sound_file, "%s", path);
    snprintf(s, sizeof s, "%s%s", path, player_was_cut() ? " (only its start: it is too long)" : "");
    say(s);
}

static void tick(void *unused)
{
    static enum player_sound was = PLAYER_STOPPED;
    static char last[60];
    static float loud;
    char s[60], w[600];
    float at, length;
    (void)unused;
    refresh(0);
    const enum player_sound now = player_state();
    if (now != was) {
        mgf_set_text(button_play, now == PLAYER_PLAYING ? "Stop" : "Play");
        if (now == PLAYER_NO_AUDIOD) say("There is no sound: audiod does not answer");
        was = now;
    }
    player_place(&at, &length);
    if (length > 0) snprintf(s, sizeof s, "%d:%02d / %d:%02d", (int)at / 60, (int)at % 60, (int)length / 60, (int)length % 60);
    else snprintf(s, sizeof s, is_card ? "a sound card" : now == PLAYER_PLAYING ? "silence comes in" : "no sound file");
    if (strcmp(s, last)) { strcpy(last, s); mgf_set_text(place_label, s); }
    const float peak = player_peak();
    loud = peak > loud * 0.85f ? peak : loud * 0.85f;
    mgf_set_value(level, (int)(100 * (loud > 1 ? 1 : loud)));
    if (peak > 1) say("Too loud: it is cut off. Sound, Output has a protection");
    /* What the protection takes away, for a second after. */
    static float most;
    static int since;
    static char told[40];
    const float down = player_held();
    if (down >= most || ++since > 20) { most = down; since = 0; }
    if (!output.protect) strcpy(s, "not protected"); else if (most >= 0.5f) snprintf(s, sizeof s, "protected: -%.0f dB", (double)most); else strcpy(s, "protected");
    if (strcmp(s, told)) { strcpy(told, s); mgf_set_text(held_label, s); }
    if (!mgf_popup_top() && player_words(w, sizeof w)) say(w);
}

/* ---- Menus ----------------------------------------------------------------------------------------- */

static void act(enum act a)
{
    char path[600], s[600], id[SACL_ID];
    const char *why = 0;
    if (a >= TURN && a <= REMOVE && chosen < 0) { say("Choose a pedal first: click on it"); return; }
    switch (a) {
    case NEW: if (may_go()) new_board(); return;
    case OPEN:
        if (!may_go() || mgf_open_file(win, ".saclboard", *file ? folder_of(file, s, sizeof s) : home, path, sizeof path)) return;
        open_board(path);
        return;
    case KEEP: save_board(0); return;
    case KEEP_AS: save_board(1); return;
    case INSTALL: install(); return;
    case QUIT: if (may_go()) mgf_quit(0); return;
    case ADD: add_pedal(); return;
    case TURN:
        strcpy(id, view[chosen].id);
        WITH(why = sacl_board_switch(board, id, !view[chosen].on));
        if (why) say(why);
        refresh(0);
        return;
    case LEFT: move_pedal(-1); return;
    case RIGHT: move_pedal(1); return;
    case CABLES: cable_dialog(); return;
    case MIDI: midi_dialog(); return;
    case ABOUT: about_pedal(); return;
    case REVIVE: WITH(why = sacl_board_revive(board, view[chosen].id)); refresh(0); if (why) say(why); return;
    case REMOVE: remove_pedal(); return;
    case RENAME:
        WITH(snprintf(s, sizeof s, "%s", sacl_board_name(board)));
        if (!mgf_input(win, "The board's name", s, path, 200) && *path) { WITH(sacl_board_rename(board, path)); }
        return;
    case SOUND: choose_sound(); return;
    case PLAY: player_play(player_state() != PLAYER_PLAYING); return;
    case REPEAT: player_repeat(mgf_menu_item_checked(item_repeat)); return;
    case OUTPUT: output_dialog(); return;
    case CARD: card_dialog(); return;
    case HELP:
        mgf_message(win, "info", "ok",
                    "Knobs: drag up and down (Shift: finely), or use the wheel. A double click sets one as it was at first.\n"
                    "Pedals: drag one to another place. The switch above it turns it on and off. A right click has more.\n"
                    "Keys: Left and Right go from knob to knob, Up and Down turn it, Space presses.\n"
                    "MIDI: choose a knob, then Pedal, MIDI, and turn one of your MIDI device's.\n\n"
                    "A sound file goes through the board, or, with Sound, Sound card, what other programs play or the microphone.");
        return;
    }
}

static void on_menu(MgfMenuItem *item, void *data) { (void)item; act((enum act)(intptr_t)data); }
static void on_act(MgfWidget *w, void *data) { (void)w; act((enum act)(intptr_t)data); }
static void on_close(MgfWidget *w, void *data) { (void)data; if (!may_go()) mgf_cancel(w); }

static void on_example(MgfMenuItem *item, void *data)
{
    char path[600];
    (void)item;
    if (!may_go()) return;
    snprintf(path, sizeof path, "%s/boards/%s.saclboard", SHARE, (const char *)data);
    open_board(path);
    file[0] = 0;                        /* (an example is not written over) */
}

static MgfMenuItem *entry(MgfMenu *m, const char *text, const char *keys, enum act a) { return mgf_menu_add(m, text, keys, on_menu, (void *)(intptr_t)a); }

static MgfMenu *pedal_menu(void)
{
    MgfMenu *m = mgf_menu_new();
    entry(m, "&Add...", "Ctrl+E", ADD);
    mgf_menu_add_separator(m);
    entry(m, "&On / off", "Ctrl+T", TURN);
    entry(m, "To the &left", "Ctrl+Left", LEFT);
    entry(m, "To the &right", "Ctrl+Right", RIGHT);
    entry(m, "&Cables...", "Ctrl+K", CABLES);
    entry(m, "M&IDI...", "Ctrl+M", MIDI);
    entry(m, "A&bout this pedal", "F1", ABOUT);
    mgf_menu_add_separator(m);
    entry(m, "Re&move", NULL, REMOVE);
    return m;
}

static void on_context(MgfWidget *w, void *data)
{
    static MgfMenu *m;
    int x, y;
    (void)data;
    if (!m) m = pedal_menu();
    mgf_context_pos(w, &x, &y);
    mgf_menu_popup(m, w, x, y);
}

static void build(void)
{
    static const char *const examples[][2] = { { "&Guitar", "guitar" }, { "&Voice", "voice" }, { "&Two ways", "two-ways" } };
    MgfWidget *bar = mgf_menubar(win);
    MgfMenu *m = mgf_menu_new(), *e = mgf_menu_new();
    entry(m, "&New board", "Ctrl+N", NEW);
    entry(m, "&Open...", "Ctrl+O", OPEN);
    for (int i = 0; i < 3; i++) mgf_menu_add(e, examples[i][0], NULL, on_example, (void *)examples[i][1]);
    mgf_menu_add_submenu(m, "&Examples", e);
    entry(m, "&Save", "Ctrl+S", KEEP);
    entry(m, "Save &as...", NULL, KEEP_AS);
    entry(m, "&Rename the board...", NULL, RENAME);
    mgf_menu_add_separator(m);
    entry(m, "&Install a pedal...", NULL, INSTALL);
    mgf_menu_add_separator(m);
    entry(m, "&Quit", "Ctrl+Q", QUIT);
    mgf_menubar_add(bar, "&File", m);
    mgf_menubar_add(bar, "&Pedal", pedal_menu());
    m = mgf_menu_new();
    entry(m, "Choose a sound &file...", "Ctrl+F", SOUND);
    entry(m, "&Play / stop", "Ctrl+P", PLAY);
    item_repeat = entry(m, "&Repeat it", NULL, REPEAT);
    mgf_menu_item_set_checkable(item_repeat, 1);
    mgf_menu_item_set_checked(item_repeat, 1);
    mgf_menu_add_separator(m);
    entry(m, "Sound &card...", "Ctrl+D", CARD);
    entry(m, "&Output...", "Ctrl+U", OUTPUT);
    mgf_menubar_add(bar, "&Sound", m);
    m = mgf_menu_new();
    entry(m, "How it &works", NULL, HELP);
    mgf_menubar_add(bar, "&Help", m);

    bar = mgf_toolbar(win);
    mgf_on(mgf_toolbar_add(bar, "Add pedal", NULL, 0, 0), MGF_CLICKED, on_act, (void *)ADD);
    mgf_toolbar_add_separator(bar);
    mgf_on(mgf_toolbar_add(bar, "Sound file", NULL, 0, 0), MGF_CLICKED, on_act, (void *)SOUND);
    button_play = mgf_toolbar_add(bar, "Play", NULL, 0, 0);
    mgf_set_size_hint(button_play, 60, -1);
    mgf_on(button_play, MGF_CLICKED, on_act, (void *)PLAY);
    place_label = mgf_label(bar, "");
    mgf_set_size_hint(place_label, 150, -1);
    mgf_label(bar, "Level");
    level = mgf_progress(bar, 100);
    mgf_set_size_hint(level, 140, -1);
    held_label = mgf_label(bar, "");
    mgf_set_size_hint(held_label, 150, -1);
    status = mgf_statusbar(win);

    MgfWidget *col = mgf_vbox(win);
    mgf_set_margins(col, 0);
    area = mgf_scrollarea(col);
    mgf_set_stretch(area, 1);
    row = mgf_widget_new(area, &row_class);
    mgf_scrollarea_set_widget(area, row);
    mgf_on(row, MGF_CONTEXT, on_context, NULL);
    mgf_on(win, MGF_CLOSE, on_close, NULL);
}

static void folder(const char *path) { mkdir(path, 0700); }

int main(int argc, char **argv)
{
    char cache[400], pedals[1000];
    const char *h = getenv("HOME");
    const struct passwd *pw;
    int linked = 0;
    if (argc > 1 && !strcmp(argv[1], "--linked")) { linked = 1; argc--; argv++; }       /* for the simulator */
    if (argc > 2 || (argc > 1 && argv[1][0] == '-')) { fprintf(stderr, "usage: sacl [BOARD.saclboard]\n"); return 2; }
    if ((!h || !*h) && (pw = getpwuid(getuid()))) h = pw->pw_dir;
    if (!h || strlen(h) >= sizeof home) { fprintf(stderr, "sacl: you have no home folder\n"); return 1; }
    strcpy(home, h);
    static const char *const made[] = { "/.cache", "/.cache/sacl", "/.config", "/.config/sacl", "/.local", "/.local/share", "/.local/share/sacl", "/.local/share/sacl/pedals" };
    for (int i = 0; i < 8; i++) { snprintf(cache, sizeof cache, "%s%s", home, made[i]); folder(cache); }
    snprintf(cache, sizeof cache, "%s/.cache/sacl", home);
    /* A file name without a folder, in a pedal, is one in the home folder. */
    static char given[1200];
    if (argc > 1) {
        if (argv[1][0] == '/' || !getcwd(given, 500)) given[0] = 0; else strcat(given, "/");
        strncat(given, argv[1], sizeof given - strlen(given) - 1);
    }
    if (chdir(home)) fprintf(stderr, "sacl: %s: cannot be entered\n", home);
    snprintf(own_pedals, sizeof own_pedals, "%s/.local/share/sacl/pedals", home);
    snprintf(pedals, sizeof pedals, "%s/pedals:%s", SHARE, own_pedals);

    mgf_init(argc, argv);
    if (!(win = mgf_window("SACL", 980, 640, MGF_RESIZABLE))) { fprintf(stderr, "sacl: cannot open a window\n"); return 1; }
    build();
    if (!(shelf = sacl_shelf_new(pedals, linked ? 0 : cache)) || !(board = player_start(shelf))) { tell("SACL cannot start", "not enough memory"); return 1; }
    sacl_shelf_cells(shelf, CELL);
    snprintf(output_file, sizeof output_file, "%s/.config/sacl/output.json", home);
    output_load(output_file, &output);
    player_output(&output);
    midi_in_start(board);
    new_board();
    if (argc > 1) open_board(given);
    mgf_set_focus(row);
    mgf_timer(50, 1, tick, NULL);
    const int code = mgf_run();
    midi_in_end();
    player_end();
    sacl_shelf_free(shelf);
    return code;
}
