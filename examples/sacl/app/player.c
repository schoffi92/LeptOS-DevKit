/* SPDX-License-Identifier: GPL-2.0-only
 * player.c - see player.h. */
#include <audio.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "atom.h"
#include "out.h"
#include "player.h"
#include "wav.h"

#define BLOCK 256
#define AHEAD 1024                      /* frames kept waiting in audiod: 21 ms */
#define STACK (128 * 1024)
#define FADE  (PLAYER_RATE / 50)

static struct sacl_board *board;
static pthread_mutex_t rest = PTHREAD_MUTEX_INITIALIZER;        /* the board's second thread is whoever has it */
static pthread_t sound_thread, rest_thread;
static atom_int ending, want, repeat = 1, state;
static atom_float peak;
static atom_int held;                   /* thousandths of a dB */

/* The file. The sound thread has `lock` for the time of one block. */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct wav wav;
static double at;                       /* frames of the file */

/* The settings, and how often they have changed. */
static pthread_mutex_t output_lock = PTHREAD_MUTEX_INITIALIZER;
static struct sacl_output output = SACL_OUTPUT_FIRST;
static atom_uint output_count = 1;
static struct sacl_protect *protect;    /* with the board */
static unsigned protect_seen;

/* The board belongs to the sound thread, or to the card once `left` is set. */
static atom_int by_card, left;

/* With `rest`. */
static char words[600];
static struct { char id[SACL_ID]; struct sacl_out out; struct card_channel *node; struct sacl_protect *protect; char name[AUDIO_NAME_MAX]; uint32_t again; int told; unsigned seen; } channel[SACL_BOARD_MOST];

void player_lock(void) { pthread_mutex_lock(&rest); }
void player_unlock(void) { pthread_mutex_unlock(&rest); }

static void nap(long ms) { nanosleep(&(struct timespec){ ms / 1000, ms % 1000 * 1000000 }, 0); }

static void say(void *user, const char *s)
{
    (void)user;
    size_t n = strlen(words);
    snprintf(words + n, sizeof words - n, "%s%s", n ? "\n" : "", s);
}

static void settings_to(struct sacl_protect *p, unsigned *seen)
{
    if (!p || *seen == output_count) return;
    pthread_mutex_lock(&output_lock);
    *seen = output_count;
    sacl_protect_set(p, &output);
    pthread_mutex_unlock(&output_lock);
}

static void note_held(struct sacl_protect *p)
{
    const int now = (int)(sacl_protect_held(p) * 1000);
    int most = held;
    while (now > most && !atom_change(&held, &most, now)) { }
}

static void end_channel(int i)
{
    sacl_out_close(&channel[i].out, 0);
    card_channel_free(channel[i].node);
    sacl_protect_free(channel[i].protect);
    memset(&channel[i], 0, sizeof channel[i]);
}

static void end_channels(void) { for (int i = 0; i < SACL_BOARD_MOST; i++) if (channel[i].id[0]) end_channel(i); }

/* A channel while SACL is a sound card. */
static void to_node(int i, const char *name, const float *frames, uint32_t count)
{
    static struct { enum sacl_fault fault; float x[BLOCK * 2]; } a;
    const char *why = 0;
    if (strncmp(channel[i].name, name, sizeof channel[i].name - 1)) {
        card_channel_free(channel[i].node);
        channel[i].node = 0;
        channel[i].again = 0;
        channel[i].told = 0;
        snprintf(channel[i].name, sizeof channel[i].name, "%s", name);
    }
    if (!channel[i].node) {
        if (channel[i].again > count) { channel[i].again -= count; return; }
        if (!(channel[i].node = card_channel_new(name, &why))) {
            char s[300];
            snprintf(s, sizeof s, "%s cannot be a channel of its own: %s", name, why);
            if (!channel[i].told) say(0, s);
            channel[i].told = 1;
            channel[i].again = PLAYER_RATE;     /* in a second */
        }
    }
    if (!channel[i].node) return;
    while (count) {
        const uint32_t n = count < BLOCK ? count : BLOCK;
        memcpy(a.x, frames, n * 2 * sizeof(float));
        a.fault = SACL_FINE;
        sacl_guard(&a.fault, a.x, n * 2);
        sacl_protect_process(channel[i].protect, a.x, n);
        if (!card_channel_put(channel[i].node, a.x, n)) { card_channel_free(channel[i].node); channel[i].node = 0; return; }
        frames += n * 2;
        count -= n;
    }
}

static void to_channel(void *user, const char *id, const char *name, const float *frames, uint32_t count)
{
    int i = 0;
    (void)user;
    while (i < SACL_BOARD_MOST - 1 && channel[i].id[0] && strcmp(channel[i].id, id)) i++;
    if (!count) { if (channel[i].id[0]) end_channel(i); return; }
    if (!channel[i].id[0]) {
        i = 0;                          /* the first free one */
        while (i < SACL_BOARD_MOST - 1 && channel[i].id[0]) i++;
        snprintf(channel[i].id, sizeof channel[i].id, "%s", id);
        sacl_out_init(&channel[i].out, PLAYER_RATE, 2);
        channel[i].seen = 0;
        if (!(channel[i].protect = sacl_protect_new(PLAYER_RATE, 2))) { channel[i].id[0] = 0; say(0, "not enough memory"); return; }
        channel[i].out.protect = channel[i].protect;
    }
    settings_to(channel[i].protect, &channel[i].seen);
    if (by_card) to_node(i, name, frames, count);
    else sacl_out_put(&channel[i].out, name, frames, count, 0);
    note_held(channel[i].protect);
}

/* The next frames of the file at the board's rate. Between two of its own
   frames a curve through four: good enough to try a board with. */
static void next(float *x, uint32_t count)
{
    pthread_mutex_lock(&lock);
    const uint32_t ch = wav.channels;
    const double step = wav.frames ? (double)wav.rate / PLAYER_RATE : 0;
    for (uint32_t i = 0; i < count; i++, x += 2) {
        if (!wav.frames || at >= wav.count) {
            x[0] = x[1] = 0;
            if (!wav.frames || !repeat) continue;
            at = 0;
        }
        const uint32_t n = (uint32_t)at;
        const float t = (float)(at - n);
        for (uint32_t c = 0; c < 2; c++) {
            const float *f = wav.frames + (c < ch ? c : 0);
            const float p1 = f[(size_t)n * ch];
            if (t == 0) { x[c] = p1; continue; }
            const float p0 = n ? f[(size_t)(n - 1) * ch] : p1, p2 = n + 1 < wav.count ? f[(size_t)(n + 1) * ch] : 0, p3 = n + 2 < wav.count ? f[(size_t)(n + 2) * ch] : 0;
            x[c] = p1 + 0.5f * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0)));
        }
        at += step;
    }
    pthread_mutex_unlock(&lock);
}

/* It is said until something is to play again. */
static void no_audiod(void) { while (!want && !ending && !by_card) nap(20); }

/* The card's work: what came in, and the file with it, through the board. */
static void card_block(float *x, uint32_t count)
{
    static float from_file[BLOCK * 2], gain;
    if (want || gain > 0) {
        const int on = want;
        next(from_file, count);
        for (uint32_t i = 0; i < count * 2; i++) {
            if (!(i & 1)) gain = on ? fminf(gain + 1.0f / FADE, 1) : fmaxf(gain - 1.0f / FADE, 0);
            x[i] += from_file[i] * gain;
        }
    }
    sacl_board_process(board, x, count);
    settings_to(protect, &protect_seen);
    sacl_protect_process(protect, x, count);
    note_held(protect);
    float top = peak;
    for (uint32_t i = 0; i < count * 2; i++) top = fmaxf(top, fabsf(x[i]));
    peak = top;
}

static void *sound(void *unused)
{
    static float x[BLOCK * 2];
    static int16_t pcm[BLOCK * 2];
    struct audio_stream out;
    while (!ending) {
        if (by_card) { left = 1; state = want ? PLAYER_PLAYING : PLAYER_STOPPED; nap(20); continue; }
        if (!want) { state = PLAYER_STOPPED; nap(20); continue; }
        if (audio_open(&out, PLAYER_RATE, 2, "SACL") != 0) { state = PLAYER_NO_AUDIOD; want = 0; no_audiod(); continue; }
        state = PLAYER_PLAYING;
        float gain = 0;                 /* it fades in */
        const uint32_t ahead = out.frames / 2 < AHEAD ? out.frames / 2 : AHEAD;
        for (int first = 1; (first || gain > 0) && !ending; first = 0) {
            const int stopping = !want || by_card;
            while (out.frames - audio_space(&out) > ahead && !ending) nap(2);
            next(x, BLOCK);
            sacl_board_process(board, x, BLOCK);
            settings_to(protect, &protect_seen);
            sacl_protect_process(protect, x, BLOCK);
            note_held(protect);
            float top = peak;
            for (int i = 0; i < BLOCK * 2; i++) {
                if (!(i & 1)) {         /* (played again before it was silent: up again) */
                    if (!stopping) gain = gain < 1 - 1.0f / FADE ? gain + 1.0f / FADE : 1;
                    else gain = gain > 1.0f / FADE ? gain - 1.0f / FADE : 0;
                }
                float v = x[i] * gain;
                top = fmaxf(top, fabsf(v));
                v *= 32767;
                pcm[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v < 0 ? v - 0.5f : v + 0.5f);
            }
            peak = top;
            if (audio_write(&out, pcm, BLOCK) != BLOCK) { state = PLAYER_NO_AUDIOD; want = 0; break; }
        }
        audio_drain(&out, 200);
        audio_close(&out);
        if (state == PLAYER_NO_AUDIOD) no_audiod();
    }
    return unused;
}

static void *keep(void *unused)
{
    for (int n = 0; !ending; n++) {
        const char *s;
        player_lock();
        sacl_board_tidy(board);
        if (by_card && n % 40 == 0 && (s = card_keep())) say(0, s);
        player_unlock();
        nap(25);
    }
    return unused;
}

struct sacl_board *player_start(struct sacl_shelf *shelf)
{
    static const struct sacl_board_to to = { 0, say, to_channel };
    pthread_attr_t a;
    if (!(protect = sacl_protect_new(PLAYER_RATE, 2)) || !(board = sacl_board_new(shelf, PLAYER_RATE, 2, &to))) return 0;
    sacl_board_watch(board, 1);
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, STACK);
    int bad = pthread_create(&sound_thread, &a, sound, 0) || pthread_create(&rest_thread, &a, keep, 0);
    pthread_attr_destroy(&a);
    return bad ? 0 : board;
}

const char *player_card(const struct player_card *c)
{
    const char *why = 0;
    player_lock();
    if (by_card) {
        card_close();                   /* the board is the sound thread's again */
        end_channels();
        by_card = 0;
    }
    if (c) {
        left = 0;
        by_card = 1;
        for (int i = 0; i < 300 && !left; i++) nap(10);
        end_channels();
        if (!left) why = "the sound does not stop";
        else why = card_open(c->from, c->heard, sacl_board_latency(board) + sacl_protect_latency(protect), card_block);
        if (why) by_card = 0;
    }
    player_unlock();
    return why;
}

void player_end(void)
{
    player_card(0);
    want = 0;
    nap(60);
    ending = 1;
    pthread_join(sound_thread, 0);
    pthread_join(rest_thread, 0);
    sacl_board_free(board);
    sacl_protect_free(protect);
    free(wav.frames);
}

static int cut;
int player_was_cut(void) { return cut; }

const char *player_load(const char *path)
{
    struct wav w, old;
    const char *why = wav_read(path, 0, 0, PLAYER_SECONDS * PLAYER_RATE, &w);
    if (why) return why;
    pthread_mutex_lock(&lock);
    old = wav;
    wav = w;
    at = 0;
    pthread_mutex_unlock(&lock);
    free(old.frames);
    cut = w.cut;
    return 0;
}

void player_play(int on)
{
    if (on && !want) {                  /* from the start */
        pthread_mutex_lock(&lock);
        at = 0;
        pthread_mutex_unlock(&lock);
    }
    want = on;
}

void player_output(const struct sacl_output *o)
{
    pthread_mutex_lock(&output_lock);
    output = *o;
    output_count++;
    pthread_mutex_unlock(&output_lock);
}

float player_held(void) { return (float)atom_swap(&held, 0) / 1000; }

void player_repeat(int on) { repeat = on; }
enum player_sound player_state(void) { return (enum player_sound)state; }
float player_peak(void) { float p = peak; peak = 0; return p; }

void player_place(float *a, float *length)
{
    pthread_mutex_lock(&lock);
    *a = wav.frames ? (float)(at / wav.rate) : 0;
    *length = wav.frames ? (float)wav.count / (float)wav.rate : 0;
    pthread_mutex_unlock(&lock);
}

int player_words(char *out, size_t size)
{
    player_lock();
    int any = words[0] != 0;
    snprintf(out, size, "%s", words);
    words[0] = 0;
    player_unlock();
    return any;
}
