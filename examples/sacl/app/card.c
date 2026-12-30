/* SPDX-License-Identifier: GPL-2.0-only
 * card.c - see card.h. */
#include <errno.h>
#include <lsound.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "atom.h"
#include "card.h"

#define TOO_LOUD 16.0f                  /* what a broken node may send is not for the pedals */

static struct { int on, heard, took; enum card_from from; uint32_t delay; card_work work; lsound *node; } card;
static atom_int other_rate;             /* the real card's, if the pedals cannot run at it */
static int told_rate, told_gone;

static void process(const struct lsound_block *b, void *unused)
{
    static float x[AUDIO_BLOCK * 2];
    const size_t size = b->frames * sizeof(float);
    (void)unused;
    for (int c = 0; c < 2; c++) memcpy(b->out[2 + c], b->in[c], size);
    other_rate = b->rate == CARD_RATE ? 0 : (int)b->rate;
    if (b->rate != CARD_RATE || b->frames > AUDIO_BLOCK) {
        for (int c = 0; c < 2; c++) memcpy(b->out[c], b->in[c], size);
        return;
    }
    for (uint32_t i = 0; i < b->frames * 2; i++) {
        const float v = b->in[i & 1][i / 2];
        x[i] = fabsf(v) <= TOO_LOUD ? v : 0;            /* (no number: 0, too) */
    }
    card.work(x, b->frames);
    for (uint32_t i = 0; i < b->frames * 2; i++) b->out[i & 1][i / 2] = x[i];
}

static const char *because(void)
{
    static char s[160];
    switch (errno) {
    case EPERM: return "you are not in the group \"audio\". An administrator can put you there: sudo usermod -s NAME";
    case ENOENT: return "there is no sound service";
    case ENOSPC: return "there are too many sound cards and effects already";
    case ELOOP: return "the sound would go round in a circle: look at Sound Links in Settings";
    default: snprintf(s, sizeof s, "%s", strerror(errno)); return s;
    }
}

/* Both sides; one that is there already is good. */
static int link_both(uint32_t from, uint32_t to)
{
    for (unsigned c = 0; c < 2; c++) if (lsound_link(from, c, to, c) < 0 && errno != EEXIST) return -1;
    return 0;
}

static struct audio_graph graph;

static const char *start(void)
{
    if (!(card.node = lsound_open("SACL", 2, 4, card.delay, process, 0))) return because();
    if (lsound_graph(&graph) < 0) return because();
    const uint32_t me = lsound_id(card.node), programs = lsound_find(&graph, "Programs"), out = lsound_card(&graph);
    if (card.from != CARD_LINKS) {
        const uint32_t from = card.from == CARD_PROGRAMS ? programs : lsound_find(&graph, AUDIO_MIC_NAME);
        if (!from) return card.from == CARD_PROGRAMS ? "there is no sound service" : "LeptOS finds no microphone";
        if (link_both(from, me)) return because();
    }
    if (!card.heard || !out) return 0;
    if (link_both(me, out)) return because();
    if (card.from != CARD_PROGRAMS) return 0;
    card.took = 1;
    for (unsigned c = 0; c < 2; c++) if (lsound_unlink(programs, c, out, c) < 0 && errno != ENOENT) return because();
    return 0;
}

static void stop(void)
{
    if (!card.node) return;
    /* audiod does so by itself only if nothing else is left at the speakers:
       a channel of Forward's may be. */
    if (card.took && !lsound_lost(card.node) && !lsound_graph(&graph)) {
        const uint32_t programs = lsound_find(&graph, "Programs"), out = lsound_card(&graph);
        if (programs && out) link_both(programs, out);
    }
    lsound_close(card.node);
    card.node = 0;
    card.took = 0;
}

const char *card_open(enum card_from from, int heard, uint32_t delay, card_work work)
{
    card_close();
    card.from = from;
    card.heard = heard;
    card.delay = delay;
    card.work = work;
    other_rate = told_rate = told_gone = 0;
    const char *why = start();
    if (why) stop();
    else card.on = 1;
    return why;
}

void card_close(void)
{
    stop();
    card.on = 0;
}

const char *card_keep(void)
{
    static char s[160];
    if (!card.on) return 0;
    if (!card.node || lsound_lost(card.node)) {
        stop();
        if (start()) stop();
        if (card.node) { if (told_gone) { told_gone = 0; return "The sound service is back"; } return 0; }
        if (told_gone) return 0;
        told_gone = 1;
        return "The sound service has ended: SACL waits for it";
    }
    const int rate = other_rate;
    if (rate == told_rate) return 0;
    told_rate = rate;
    if (!rate) return 0;
    snprintf(s, sizeof s, "The computer's sound card runs at %d Hz and the pedals need %d: the sound goes past them", rate, CARD_RATE);
    return s;
}

/* ---- Channels ------------------------------------------------------------------------------- */

#define RING  16384                     /* frames, a power of two */
#define FIRST 2400                      /* so many wait before it is heard: they come every 25 ms */

struct card_channel { lsound *node; atom_uint put, got; int plays; float ring[RING * 2]; };

static void give(const struct lsound_block *b, void *data)
{
    struct card_channel *h = data;
    uint32_t got = h->got;
    const uint32_t have = h->put - got;
    if (have >= FIRST) h->plays = 1;
    for (uint32_t i = 0; i < b->frames; i++) {
        const int any = h->plays && i < have;
        const float *f = h->ring + (size_t)(got % RING) * 2;
        for (int c = 0; c < 2; c++) b->out[c][i] = any ? f[c] : 0;
        got += any;
    }
    if (have < b->frames) h->plays = 0;
    h->got = got;
}

struct card_channel *card_channel_new(const char *name, const char **why)
{
    char s[AUDIO_NAME_MAX];
    size_t n = 0;
    /* A name in the graph may not begin with a digit or have a colon. */
    if (*name >= '0' && *name <= '9') s[n++] = '_';
    for (; *name && n < sizeof s - 1; name++) s[n++] = *name == ':' ? '-' : *name;
    if (((unsigned char)*name & 0xC0) == 0x80) {        /* cut within a letter: without it */
        while (n && ((unsigned char)s[n - 1] & 0xC0) == 0x80) n--;
        if (n) n--;
    }
    s[n] = 0;
    struct card_channel *h = calloc(1, sizeof *h);
    if (!h) { *why = "not enough memory"; return 0; }
    if (!(h->node = lsound_open(n ? s : "Forward", 0, 2, 0, give, h))) { *why = because(); free(h); return 0; }
    const uint32_t out = lsound_graph(&graph) < 0 ? 0 : lsound_card(&graph);
    if (out && link_both(lsound_id(h->node), out)) { *why = because(); card_channel_free(h); return 0; }
    return h;
}

int card_channel_put(struct card_channel *h, const float *frames, uint32_t count)
{
    if (lsound_lost(h->node)) return 0;
    uint32_t put = h->put;
    const uint32_t room = RING - (put - h->got);
    if (count > room) count = room;     /* nobody takes it: lost */
    for (uint32_t i = 0; i < count; i++, put++, frames += 2) memcpy(h->ring + (size_t)(put % RING) * 2, frames, 2 * sizeof(float));
    h->put = put;
    return 1;
}

void card_channel_free(struct card_channel *h)
{
    if (!h) return;
    if (h->node) lsound_close(h->node);
    free(h);
}
