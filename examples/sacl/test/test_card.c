/* SPDX-License-Identifier: GPL-2.0-only
 * test_card.c PACKS CACHE - SACL as a sound card (app/player.c, app/card.c)
 * with an audiod and a libsound of our own: each node has a thread, and what
 * is linked is kept in a list. */
#include <audio.h>
#include <errno.h>
#include <lsound.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "player.h"

/* ---- audiod: nodes 1 Programs, 2 the card, 3 Microphone (if there is one) --------------------- */

#define NODES 12
struct lsound {
    uint32_t id; char name[AUDIO_NAME_MAX]; unsigned ins, outs, delay; lsound_process fn; void *data;
    pthread_t thread; atomic_int end, lost, blocks; atomic_uint top[4];         /* the loudest, in thousandths */
};
static pthread_mutex_t mine = PTHREAD_MUTEX_INITIALIZER;
static struct lsound *node[NODES];
static struct audio_graph_link links[64];
static uint32_t link_count, next_id = 10;
static atomic_int refuse, rate = 48000, microphone, in_level = 100, streams, opened;
static atomic_int nonsense;

int audio_open(struct audio_stream *s, uint32_t r, uint32_t c, const char *what) { (void)r; (void)what; s->frames = 4096; s->channels = c; streams++; opened++; return 0; }
int64_t audio_write(struct audio_stream *s, const int16_t *f, uint32_t n) { (void)s; (void)f; usleep(300); return n; }
uint32_t audio_space(const struct audio_stream *s) { return s->frames; }
int audio_drain(struct audio_stream *s, uint32_t ms) { (void)s; (void)ms; return 0; }
int audio_close(struct audio_stream *s) { (void)s; streams--; return 0; }

static void *blocks(void *data)
{
    struct lsound *l = data;
    static _Thread_local float in[2][AUDIO_BLOCK], out[4][AUDIO_BLOCK];
    const float *const i2[] = { in[0], in[1] };
    float *const o4[] = { out[0], out[1], out[2], out[3] };
    struct lsound_block b = { .frames = AUDIO_BLOCK, .in = i2, .out = o4 };
    while (!l->end) {
        if (l->lost) { usleep(1000); continue; }
        for (int i = 0; i < AUDIO_BLOCK; i++) in[0][i] = in[1][i] = nonsense ? (i & 1 ? NAN : 1e9f) : (float)in_level / 1000 * (float)sin(2 * M_PI * 3 * i / AUDIO_BLOCK);
        b.rate = (uint32_t)rate; b.frame += AUDIO_BLOCK;
        memset(out, 0x7f, sizeof out);          /* all of it is to be written */
        l->fn(&b, l->data);
        for (unsigned o = 0; o < l->outs; o++) {
            float top = 0;
            for (int i = 0; i < AUDIO_BLOCK; i++) top = fabsf(out[o][i]) > top ? fabsf(out[o][i]) : top;
            l->top[o] = (unsigned)(top * 1000 + 0.5f);
        }
        l->blocks++;
        usleep(1500);
    }
    return 0;
}

lsound *lsound_open(const char *name, unsigned ins, unsigned outs, unsigned delay, lsound_process fn, void *data)
{
    if (refuse) { errno = refuse; return 0; }
    if (strlen(name) >= AUDIO_NAME_MAX || !*name || (*name >= '0' && *name <= '9') || strchr(name, ':')) { errno = EINVAL; return 0; }
    struct lsound *l = calloc(1, sizeof *l);
    pthread_mutex_lock(&mine);
    int i = 0, n = 0;
    for (int k = 0; k < NODES; k++) n += node[k] != 0;
    while (node[i]) i++;
    if (n == AUDIO_NODES_EACH) { pthread_mutex_unlock(&mine); free(l); errno = ENOSPC; return 0; }
    node[i] = l;
    l->id = next_id++; l->ins = ins; l->outs = outs; l->delay = delay; l->fn = fn; l->data = data;
    strcpy(l->name, name);
    pthread_mutex_unlock(&mine);
    pthread_create(&l->thread, 0, blocks, l);
    return l;
}

/* As audiod's: what the card heard only of this one hears Programs again. */
static void forget(uint32_t id)
{
    for (unsigned c = 0; c < 2; c++) {
        int had = 0, others = 0;
        for (uint32_t i = 0; i < link_count; i++) if (links[i].to == 2 && links[i].in == c) { if (links[i].from == id) had = 1; else others = 1; }
        for (uint32_t i = 0; i < link_count; i++) if ((links[i].from == id || links[i].to == id) && ((links[i].from == id ? links[i].out : links[i].in) & 1) == c) links[i--] = links[--link_count];
        if (had && !others) links[link_count++] = (struct audio_graph_link){ 1, c, 2, c };
    }
}

void lsound_close(lsound *l)
{
    l->end = 1;
    pthread_join(l->thread, 0);
    pthread_mutex_lock(&mine);
    for (int i = 0; i < NODES; i++) if (node[i] == l) node[i] = 0;
    forget(l->id);
    pthread_mutex_unlock(&mine);
    free(l);
}
uint32_t lsound_id(const lsound *l) { return l->id; }
int lsound_lost(const lsound *l) { return l->lost; }

static int is_link(uint32_t from, unsigned out, uint32_t to, unsigned in)
{
    for (uint32_t i = 0; i < link_count; i++) if (links[i].from == from && links[i].out == out && links[i].to == to && links[i].in == in) return (int)i + 1;
    return 0;
}
int lsound_link(uint32_t from, unsigned out, uint32_t to, unsigned in)
{
    pthread_mutex_lock(&mine);
    const int there = is_link(from, out, to, in);
    if (!there) links[link_count++] = (struct audio_graph_link){ from, out, to, in };
    pthread_mutex_unlock(&mine);
    if (there) errno = EEXIST;
    return there ? -1 : 0;
}
int lsound_unlink(uint32_t from, unsigned out, uint32_t to, unsigned in)
{
    pthread_mutex_lock(&mine);
    const int there = is_link(from, out, to, in);
    if (there) links[there - 1] = links[--link_count];
    pthread_mutex_unlock(&mine);
    if (!there) errno = ENOENT;
    return there ? 0 : -1;
}
int lsound_graph(struct audio_graph *g)
{
    if (refuse) { errno = refuse; return -1; }
    memset(g, 0, sizeof *g);
    g->nodes = microphone ? 3 : 2;
    pthread_mutex_lock(&mine);
    g->links = link_count;
    memcpy(g->link, links, link_count * sizeof *links);
    pthread_mutex_unlock(&mine);
    return 0;
}
uint32_t lsound_find(const struct audio_graph *g, const char *name) { return !strcmp(name, "Programs") ? 1 : !strcmp(name, AUDIO_MIC_NAME) && g->nodes == 3 ? 3 : 0; }
uint32_t lsound_card(const struct audio_graph *g) { (void)g; return 2; }

/* ---- The tests -------------------------------------------------------------------------------- */

static int bad;
static void check(const char *what, int ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); bad += !ok; }

static int about(const char *name, int out, unsigned want)      /* within 2 s: as loud */
{
    unsigned got = 0;
    for (int i = 0; i < 400; i++, usleep(5000)) {
        int there = 0;
        pthread_mutex_lock(&mine);
        for (int k = 0; k < NODES; k++) if (node[k] && !strcmp(node[k]->name, name) && node[k]->blocks > 3) { there = 1; got = node[k]->top[out]; }
        pthread_mutex_unlock(&mine);
        if (there && got + 3 + want / 50 >= want && got <= want + 3 + want / 50) return 1;
    }
    printf("  %s:%d %u, not %u\n", name, out, got, want);
    return 0;
}
static uint32_t id_of(const char *name)
{
    uint32_t id = 0;
    pthread_mutex_lock(&mine);
    for (int k = 0; k < NODES; k++) if (node[k] && !strcmp(node[k]->name, name)) id = node[k]->id;
    pthread_mutex_unlock(&mine);
    return id;
}
static int linked(uint32_t from, uint32_t to)
{
    pthread_mutex_lock(&mine);
    const int n = !!is_link(from, 0, to, 0) + !!is_link(from, 1, to, 1);
    pthread_mutex_unlock(&mine);
    return n;
}
static int said(const char *what)
{
    static char w[600];
    for (int i = 0; i < 600; i++, usleep(5000)) if (player_words(w, sizeof w) && strstr(w, what)) return 1;
    return 0;
}
static int gone(const char *name) { for (int i = 0; i < 400; i++, usleep(5000)) if (!id_of(name)) return 1; return 0; }

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    struct sacl_shelf *shelf = sacl_shelf_new(argv[1], argv[2]);
    if (getenv("SACL_CELL")) sacl_shelf_cells(shelf, getenv("SACL_CELL"));
    struct sacl_board *b = player_start(shelf);
    const struct player_card programs = { CARD_PROGRAMS, 1 }, mic = { CARD_MICROPHONE, 1 }, unheard = { CARD_PROGRAMS, 0 }, only = { CARD_LINKS, 0 };
    const char *why;
    struct sacl_output o = SACL_OUTPUT_FIRST;
    if (!b) return 1;
    o.average = 0; o.low_cut = 0; player_output(&o);
    lsound_link(1, 0, 2, 0); lsound_link(1, 1, 2, 1);
    refuse = EPERM; why = player_card(&programs); check("not in the group: said, with what to do", why && strstr(why, "usermod")); refuse = 0;
    check("and what programs play is heard as before", linked(1, 2) == 2 && link_count == 2);
    check("a card", !player_card(&programs));
    check("programs go through it, and not past it", linked(1, id_of("SACL")) == 2 && linked(id_of("SACL"), 2) == 2 && !linked(1, 2));
    check("the sound comes out", about("SACL", 0, 100) && about("SACL", 1, 100) && about("SACL", 2, 100));
    player_lock(); sacl_board_add(b, "cleanboost", 0, 0); sacl_board_set(b, "cleanboost", "boost.gain", "6"); player_unlock();
    check("louder by a pedal, raw as before", about("SACL", 0, 200) && about("SACL", 3, 100));
    in_level = 900; check("the protection is there too", about("SACL", 0, 891) && about("SACL", 2, 900)); in_level = 100;
    nonsense = 1; check("nonsense comes in: silence goes out, and no pedal is muted", about("SACL", 0, 0)); nonsense = 0; check("then sound again", about("SACL", 0, 200));
    rate = 44100; check("another rate: past the pedals", about("SACL", 0, 100)); check("and said", said("44100")); rate = 48000; check("the right one again", about("SACL", 0, 200));
    player_lock(); sacl_board_remove(b, "cleanboost"); sacl_board_add(b, "forward", 0, 0); sacl_board_set(b, "forward", "forward.name", "1:Gitarre \xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4"); sacl_board_set(b, "forward", "forward.forward", "On"); player_unlock();
    check("Forward: a node, its name made fit", about("_1-Gitarre \xc3\xa4\xc3\xa4", 0, 100) && linked(id_of("_1-Gitarre \xc3\xa4\xc3\xa4"), 2) == 2);
    check("no program's stream", streams == 0 && about("SACL", 0, 0));
    player_lock(); sacl_board_set(b, "forward", "forward.name", "Two"); player_unlock(); check("another name", about("Two", 1, 100) && gone("_1-Gitarre \xc3\xa4\xc3\xa4"));
    for (int i = 0; i < 3; i++) { char id[16]; snprintf(id, sizeof id, "f%d", i); player_lock(); sacl_board_add(b, "forward", id, 0); sacl_board_set(b, id, "forward.name", id); sacl_board_set(b, id, "forward.pass", "Same sound"); sacl_board_set(b, id, "forward.forward", "On"); player_unlock(); }
    check("too many: said", said("too many"));
    for (int i = 0; i < 3; i++) { char id[16]; snprintf(id, sizeof id, "f%d", i); player_lock(); sacl_board_remove(b, id); player_unlock(); }
    /* audiod ends, and comes back. */
    { const uint32_t was = id_of("SACL"), two = id_of("Two"); refuse = ENOENT; pthread_mutex_lock(&mine); for (int k = 0; k < NODES; k++) if (node[k]) node[k]->lost = 1;
      link_count = 0; links[link_count++] = (struct audio_graph_link){ 1, 0, 2, 0 }; links[link_count++] = (struct audio_graph_link){ 1, 1, 2, 1 }; pthread_mutex_unlock(&mine);
      check("audiod ends: said", said("has ended")); refuse = 0; check("a new one: said", said("is back"));
      check("and the card is there again", about("SACL", 2, 100) && id_of("SACL") != was && linked(1, id_of("SACL")) == 2 && !linked(1, 2));
      for (int i = 0; i < 400 && (id_of("Two") == two || !id_of("Two")); i++) usleep(5000);
      check("and Forward's channel", id_of("Two") != two && about("Two", 0, 100) && linked(id_of("Two"), 2) == 2); }
    player_play(1); usleep(50000); check("still a card while a file plays", player_state() == PLAYER_PLAYING && streams == 0);
    player_card(0); check("no card any more: programs are heard, though Forward was", linked(1, 2) == 2 && !id_of("SACL") && link_count == 2);
    for (int i = 0; i < 400 && !streams; i++) usleep(5000);
    check("and the file goes on as a program", streams > 0);
    why = player_card(&mic); check("no microphone: said", why && strstr(why, "microphone")); check("and not left half done", !id_of("SACL") && linked(1, 2) == 2);
    microphone = 1; check("a microphone", !player_card(&mic) && linked(3, id_of("SACL")) == 2 && linked(id_of("SACL"), 2) == 2 && linked(1, 2) == 2);
    check("not heard", !player_card(&unheard) && linked(1, id_of("SACL")) == 2 && !linked(id_of("SACL"), 2) && linked(1, 2) == 2);
    check("only what is linked", !player_card(&only) && !linked(1, id_of("SACL")) && !linked(id_of("SACL"), 2));
    for (int i = 0; i < 40; i++) {      /* to and fro, with everything going on */
        player_card(i % 3 == 0 ? 0 : i % 3 == 1 ? &programs : &mic); player_play(i % 4 < 2);
        player_lock(); sacl_board_switch(b, "forward", i & 1); if (i % 5 == 0) sacl_board_add(b, "delay", 0, 0); else if (i % 5 == 3) sacl_board_remove(b, "delay"); player_unlock();
        usleep(3000);
    }
    check("to and fro", !player_card(&programs) && about("SACL", 2, 100));
    player_end();
    { int left = 0; for (int k = 0; k < NODES; k++) left += node[k] != 0; check("the end: nothing is left", !left && streams == 0 && link_count == 2 && linked(1, 2) == 2); }
    sacl_shelf_free(shelf);
    printf("%d failed\n", bad);
    return bad != 0;
}
