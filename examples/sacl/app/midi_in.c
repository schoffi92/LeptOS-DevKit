/* SPDX-License-Identifier: GPL-2.0-only
 * midi_in.c - see midi_in.h. */
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "atom.h"
#include "midi.h"
#include "midi_in.h"
#include "player.h"

#define STACK (128 * 1024)
#define REST  700000000ll               /* ns */

static struct sacl_board *board;
static atom_int ending;
static pthread_t finder;
static int running;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;        /* for all below; taken after player_lock() */
static struct reader { pthread_t thread; int used, over; struct sacl_midi_device device; } readers[SACL_MIDI_DEVICES];
static int learning, learnt;
static struct sacl_link last;           /* what was learnt */
static int64_t last_came;

static int64_t now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

/* 1: the message was to be learnt, and is not for the board. */
static int learn(const struct sacl_midi_event *e)
{
    struct sacl_link l;
    int taken = 0;
    pthread_mutex_lock(&lock);
    if (sacl_link_of(e->byte, e->size, &l)) {
        const int same = l.from == last.from && l.number == last.number && l.channel == last.channel;
        const int64_t t = now();
        taken = learning && !(same && t - last_came < REST);
        if (same || taken) last_came = t;
        if (taken) { last = l; learning = 0; learnt = 1; }
    }
    pthread_mutex_unlock(&lock);
    return taken;
}

static void *read_one(void *data)
{
    struct reader *r = data;
    struct sacl_midi_in in = { .id = r->device.id };
    struct sacl_midi_event e[SACL_MIDI_MOST];
    for (int n = 0; !ending && n >= 0;) {
        n = sacl_midi_read(&in, e, SACL_MIDI_MOST, 250);
        for (int i = 0; i < n; i++) {
            if (e[i].piece || learn(&e[i])) continue;
            player_lock();
            sacl_board_midi(board, e[i].byte, e[i].size);
            player_unlock();
        }
    }
    pthread_mutex_lock(&lock);
    r->over = 1;
    pthread_mutex_unlock(&lock);
    return 0;
}

static void begin(const struct sacl_midi_device *d)
{
    pthread_attr_t a;
    for (int i = 0; i < SACL_MIDI_DEVICES; i++) if (readers[i].used && !readers[i].over && readers[i].device.id == d->id) return;
    for (int i = 0; i < SACL_MIDI_DEVICES; i++) {
        struct reader *r = &readers[i];
        if (r->used) continue;
        r->device = *d;
        r->over = 0;
        pthread_attr_init(&a);
        pthread_attr_setstacksize(&a, STACK);
        r->used = !pthread_create(&r->thread, &a, read_one, r);
        pthread_attr_destroy(&a);
        return;
    }
}

static void *find(void *unused)
{
    struct sacl_midi_device d[SACL_MIDI_DEVICES];
    for (int n = 0; !ending; n++) {
        if (n % 10 == 0) {
            const int count = sacl_midi_list(d, SACL_MIDI_DEVICES);
            for (int i = 0; i < SACL_MIDI_DEVICES; i++) {
                pthread_mutex_lock(&lock);
                const int over = readers[i].used && readers[i].over;
                pthread_mutex_unlock(&lock);
                if (!over) continue;
                pthread_join(readers[i].thread, 0);
                pthread_mutex_lock(&lock);
                readers[i].used = 0;
                pthread_mutex_unlock(&lock);
            }
            pthread_mutex_lock(&lock);
            for (int i = 0; i < count; i++) if (d[i].ins) begin(&d[i]);
            pthread_mutex_unlock(&lock);
        }
        nanosleep(&(struct timespec){ 0, 100000000 }, 0);
    }
    for (int i = 0; i < SACL_MIDI_DEVICES; i++) if (readers[i].used) pthread_join(readers[i].thread, 0);
    return unused;
}

int midi_in_start(struct sacl_board *b)
{
    pthread_attr_t a;
    board = b;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, STACK);
    running = !pthread_create(&finder, &a, find, 0);
    pthread_attr_destroy(&a);
    return running;
}

void midi_in_end(void)
{
    ending = 1;
    if (running) pthread_join(finder, 0);
    running = 0;
}

void midi_in_learn(int on)
{
    pthread_mutex_lock(&lock);
    learning = on;
    learnt = 0;
    pthread_mutex_unlock(&lock);
}

int midi_in_learnt(struct sacl_link *l)
{
    pthread_mutex_lock(&lock);
    const int is = learnt;
    if (is) *l = last;
    learnt = 0;
    pthread_mutex_unlock(&lock);
    return is;
}

int midi_in_names(char *out, size_t size)
{
    int n = 0;
    *out = 0;
    pthread_mutex_lock(&lock);
    for (int i = 0; i < SACL_MIDI_DEVICES; i++) {
        if (!readers[i].used || readers[i].over) continue;
        const size_t at = strlen(out);
        snprintf(out + at, size - at, "%s%s", n++ ? ", " : "", readers[i].device.name);
    }
    pthread_mutex_unlock(&lock);
    return n;
}
