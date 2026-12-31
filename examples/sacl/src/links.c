/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * links.c - see links.h. What a MIDI message means for a board's settings; the
 * settings themselves are board.c's.
 */
#include <math.h>
#include <string.h>
#include "links.h"

static int wide(const struct sacl_param *p)     /* 20 Hz to 20 kHz: each doubling as far as the next */
{
    return p->min > 0 && p->max / p->min >= 30 && !(p->flags & SACL_WHOLE);
}

float sacl_param_part(const struct sacl_param *p, float v)
{
    if (p->max <= p->min) return 0;
    float f = wide(p) ? logf(v / p->min) / logf(p->max / p->min) : (v - p->min) / (p->max - p->min);
    return f < 0 || f != f ? 0 : f > 1 ? 1 : f;
}

float sacl_param_at(const struct sacl_param *p, float part)
{
    part = part < 0 ? 0 : part > 1 ? 1 : part;
    float v = wide(p) ? p->min * powf(p->max / p->min, part) : p->min + part * (p->max - p->min);
    if (p->flags & SACL_WHOLE) v = roundf(v);
    /* No more digits than one can see. */
    float fine = p->max - p->min > 200 ? 1 : p->max - p->min > 10 ? 0.1f : 0.01f;
    if (wide(p)) fine = v >= 100 ? 1 : v >= 10 ? 0.1f : 0.01f;
    v = roundf(v / fine) * fine;
    return v < p->min ? p->min : v > p->max ? p->max : v;
}

/* A message's link, and how far it is turned (0 to 1), or how hard the key
   was hit; 0: it was let go. */
static int read(const uint8_t *m, int size, struct sacl_link *l, float *part)
{
    const int kind = m[0] >> 4;
    if (size < 2 || size > 3 || kind == 15) return 0;
    const int value = size == 3 ? m[2] & 127 : 0;
    memset(l, 0, sizeof *l);
    l->step = 1;
    l->channel = (m[0] & 15) + 1;
    l->number = m[1] & 127;
    *part = (float)value / 127;
    switch (kind) {
    case 8: *part = 0; l->from = SACL_LINK_NOTE; return size == 3;
    case 9: l->from = SACL_LINK_NOTE; return size == 3;
    /* 120 and up are no knobs: "all sound off" and the like. */
    case 11: l->from = SACL_LINK_CONTROL; return size == 3 && l->number < 120;
    case 12: *part = 1; l->from = SACL_LINK_PROGRAM; return size == 2;
    /* The middle, 8192, is just that. */
    case 14: {
        const int x = (m[1] & 127) | value << 7;
        *part = x <= 8192 ? (float)x / 16384 : 0.5f + (float)(x - 8192) / 16382;
        l->number = 0;
        l->from = SACL_LINK_BEND;
        return size == 3;
    }
    }
    return 0;
}

int sacl_link_of(const uint8_t *message, int size, struct sacl_link *l)
{
    float part;
    return read(message, size, l, &part) && part > 0;
}

int link_same(const struct sacl_link *a, const struct sacl_link *b)
{
    return a->from == b->from && a->channel == b->channel && a->number == b->number && !strcmp(a->id, b->id) && !strcmp(a->what, b->what);
}

const char *link_wrong(const struct sacl_link *l, const struct sacl_param *p)
{
    if ((int)l->from < SACL_LINK_CONTROL || l->from > SACL_LINK_BEND || l->channel < 0 || l->channel > 16 || l->number < 0 ||
        l->number > (l->from == SACL_LINK_CONTROL ? 119 : 127)) return "there is no such MIDI message";
    if (!p) return l->from == SACL_LINK_BEND ? "a pitch wheel turns nothing on" : 0;
    if (p->flags & (SACL_OUTPUT | SACL_SAVE | SACL_FILE | SACL_TEXT)) return "it is not a setting that MIDI can turn";
    const int press = p->choices || p->flags & SACL_TRIGGER;
    if (l->from == SACL_LINK_PROGRAM && !press) return "a program change turns no knob";
    if (l->from == SACL_LINK_BEND && press && !l->hold) return "a pitch wheel presses nothing";
    if (l->part && !(l->low >= p->min && l->low <= p->max && l->high >= p->min && l->high <= p->max)) return "it goes further than the setting";
    return 0;
}

int link_takes(const struct sacl_link *l, const uint8_t *message, int size, struct link_turn *t)
{
    struct sacl_link m;
    if (!read(message, size, &m, &t->part) || m.from != l->from || m.number != l->number || (l->channel && m.channel != l->channel)) return 0;
    t->down = m.from == SACL_LINK_NOTE ? t->part > 0 : t->part >= 0.5f;
    t->pressed = t->down && (!t->was || m.from == SACL_LINK_PROGRAM);
    t->was = t->down;
    t->key = m.from == SACL_LINK_NOTE;
    return 1;
}

int link_switch(const struct sacl_link *l, const struct link_turn *t, int on)
{
    return l->hold ? t->down : t->pressed ? !on : on;
}

int link_value(const struct sacl_link *l, const struct link_turn *t, const struct sacl_param *p, float now, float *to)
{
    if (p->flags & SACL_TRIGGER) { *to = p->max; return t->pressed; }
    if (p->choices && !l->hold) {
        const int n = (int)(p->max - p->min) + 1, at = (int)(now - p->min) + l->step % n;
        *to = p->min + (float)((at + n) % n);
        return t->pressed;
    }
    if (t->key && !p->choices && !l->hold && !t->down) return 0;        /* a key let go: the knob stays */
    const float part = t->key && p->choices ? (float)t->down : t->part;
    if (!l->part) *to = sacl_param_at(p, part);
    else {
        *to = l->low + (l->high - l->low) * part;
        if (p->flags & SACL_WHOLE) *to = roundf(*to);
        *to = *to < p->min ? p->min : *to > p->max ? p->max : *to;
    }
    return *to != now;
}

/* ---- In the board's file ------------------------------------------------------------ */

static const char *const kinds[] = { "control", "note", "program", "bend" };

static int whole(const struct json *j, int *to)
{
    if (!j) return 1;
    if (j->type != JSON_NUMBER || !(fabs(j->number) < 1000) || j->number != floor(j->number)) return 0;
    *to = (int)j->number;
    return 1;
}

int link_read(const struct json *j, struct sacl_link *l)
{
    const char *id = json_words(j, "pedal"), *what = json_words(j, "set");
    const struct json *hold = json_get(j, "hold"), *low = json_get(j, "from"), *high = json_get(j, "to"), *n = 0;
    memset(l, 0, sizeof *l);
    l->step = 1;
    for (int i = 0; i < 4; i++) {
        const struct json *k = json_get(j, kinds[i]);
        if (!k) continue;
        if (n) return 0;
        n = k;
        l->from = (enum sacl_link_from)i;
    }
    if (!n || (l->from == SACL_LINK_BEND ? n->type != JSON_TRUE : !whole(n, &l->number))) return 0;
    if (!id || strlen(id) >= sizeof l->id || (json_get(j, "set") && !what) || (what && (!*what || strlen(what) >= sizeof l->what))) return 0;
    if (hold && hold->type != JSON_TRUE && hold->type != JSON_FALSE) return 0;
    if (!whole(json_get(j, "channel"), &l->channel) || !whole(json_get(j, "step"), &l->step)) return 0;
    strcpy(l->id, id);
    if (what) strcpy(l->what, what);
    l->hold = hold && hold->type == JSON_TRUE;
    if (!low && !high) return 1;
    if (!low || !high || low->type != JSON_NUMBER || high->type != JSON_NUMBER) return 0;
    l->part = 1;
    l->low = (float)low->number;
    l->high = (float)high->number;
    return 1;
}

struct json *link_json(const struct sacl_link *l, struct json *(*number)(float), int *bad)
{
    struct json *o = json_new(JSON_OBJECT);
    json_add(o, kinds[l->from], l->from == SACL_LINK_BEND ? json_new(JSON_TRUE) : json_new_number(l->number), bad);
    if (l->channel) json_add(o, "channel", json_new_number(l->channel), bad);
    json_add(o, "pedal", json_new_text(l->id), bad);
    if (l->what[0]) json_add(o, "set", json_new_text(l->what), bad);
    if (l->hold) json_add(o, "hold", json_new(JSON_TRUE), bad);
    if (l->step != 1) json_add(o, "step", json_new_number(l->step), bad);
    if (l->part) {
        json_add(o, "from", number(l->low), bad);
        json_add(o, "to", number(l->high), bad);
    }
    return o;
}
