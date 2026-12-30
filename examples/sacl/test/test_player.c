/* SPDX-License-Identifier: GPL-2.0-only
 * test_player.c PACKS CACHE TMP - app/player.c with an audiod of our own:
 * a file through a board, while another thread changes the board. */
#include <audio.h>
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "output.h"
#include "player.h"
#include "wav.h"

#define RING 4096
#define KEEP (48000 * 60)
static atomic_int refuse, opened, closed, last;
static _Atomic uint32_t n;
static _Atomic(struct audio_stream *) ours;     /* (Forward has others) */
static int16_t heard[KEEP * 2];
int audio_open(struct audio_stream *s, uint32_t rate, uint32_t channels, const char *what)
{
    if (!strcmp(what, "SACL")) ours = s;
    if (refuse || rate != 48000 || channels != 2) return -2;
    s->frames = RING; s->channels = 2; opened++; return 0;
}
int64_t audio_write(struct audio_stream *s, const int16_t *f, uint32_t count)
{
    if (s != ours) return count;
    usleep(300);
    if (n + count < KEEP) { memcpy(heard + (size_t)n * 2, f, count * 4); n += count; }
    last = f[count * 2 - 1];
    return count;
}
uint32_t audio_space(const struct audio_stream *s) { return s->frames; }
int audio_drain(struct audio_stream *s, uint32_t ms) { (void)s; (void)ms; return 0; }
int audio_close(struct audio_stream *s) { (void)s; closed++; return 0; }

static int bad;
static void check(const char *what, int ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); bad += !ok; }
static int until(int state) { for (int i = 0; i < 300; i++) { if ((int)player_state() == state) return 1; usleep(10000); } return 0; }

/* How much of 48000 frames from `at` is not a sine of `hz`, against what is. */
static double off(uint32_t at, double hz)
{
    double a = 0, b = 0, all = 0;
    for (int i = 0; i < 48000; i++) { double v = heard[2 * (at + (uint32_t)i)], p = 2 * M_PI * hz * i / 48000; a += v * sin(p); b += v * cos(p); all += v * v; }
    const double tone = 2 * (a * a + b * b) / 48000;
    return all > 0 ? sqrt(fmax(0, all - tone) / all) : 1;
}

int main(int argc, char **argv)
{
    if (argc < 4 || chdir(argv[3])) return 2;           /* (Forward writes where one is) */
    struct sacl_shelf *shelf = sacl_shelf_new(argv[1], argv[2]);
    if (getenv("SACL_CELL")) sacl_shelf_cells(shelf, getenv("SACL_CELL"));
    struct sacl_board *b = player_start(shelf);
    char path[600], w[400];
    static float x[44100 * 2];
    struct wav_out f;
    float at, length;
    if (!b) return 1;
    check("stopped at first", until(PLAYER_STOPPED));
    snprintf(path, sizeof path, "%s/none.wav", argv[3]);
    check("no such file: why not", player_load(path) != 0);
    snprintf(path, sizeof path, "%s/tone.wav", argv[3]);
    for (int i = 0; i < 44100 * 2; i++) x[i] = 0.4f * (float)sin(2 * M_PI * 441 * i / 44100);
    if (wav_begin(&f, path, 44100, 1) || wav_more(&f, x, 44100 * 2) || wav_end(&f, 1)) return 1;
    check("a file of 44.1 kHz", !player_load(path) && !player_was_cut());
    player_place(&at, &length); check("two seconds long", at == 0 && fabsf(length - 2) < 0.001f);
    refuse = 1; player_play(1); check("no audiod: said", until(PLAYER_NO_AUDIOD)); refuse = 0;
    player_play(1); check("then there is", until(PLAYER_PLAYING));
    for (int i = 0; i < 500 && n < 48000 * 4; i++) usleep(10000);
    const double o = off(1000, 441), o2 = off(48000 + 47000 + 4000, 441);
    printf("  off by %.5f, and over the seam %.5f\n", o, o2);
    check("the same tone at 48 kHz", o < 0.001);
    check("and it repeats", o2 < 0.01 && player_peak() > 0.39f);
    player_play(0); usleep(1500); player_play(1); usleep(100000); player_peak(); usleep(100000);
    check("stopped and played at once: as loud as before", player_peak() > 0.39f && player_state() == PLAYER_PLAYING);
    { int most = 0; const uint32_t m = n; for (uint32_t i = m - 4800; i < m; i++) most = abs(heard[2 * i]) > most ? abs(heard[2 * i]) : most;
      check("in what audiod gets, too", most > 0.39 * 32767); }
    /* Too loud a board, held down; and the volume. */
    { struct sacl_output o = SACL_OUTPUT_FIRST, back;
      player_lock(); sacl_board_add(b, "cleanboost", 0, 0); sacl_board_set(b, "cleanboost", "boost.gain", "20"); player_unlock();
      usleep(100000); player_peak(); player_held(); usleep(200000);
      float loud = player_peak(), down = player_held(); printf("  20 dB louder: %.3f, held down %.1f dB\n", loud, down);
      check("protected from the start", loud <= 0.8913f && loud > 0.6f && down > 8);
      o.volume = -20; player_output(&o); usleep(900000); player_peak(); usleep(100000); loud = player_peak(); check("the volume", loud < 0.45f && loud > 0.3f);
      o.volume = 0; o.protect = 0; player_output(&o); usleep(100000); player_peak(); player_held(); usleep(100000); check("not protected, if so wanted", player_peak() > 3 && player_held() == 0);
      snprintf(path, sizeof path, "%s/output.json", argv[3]); o.highest = -6; o.average = 0; o.low_cut = 80.5f; o.volume = -7;
      check("the settings are saved", !output_save(path, &o)); output_load(path, &back); check("and read", !memcmp(&o, &back, sizeof o));
      FILE *t = fopen(path, "w"); fputs("{\"volume\": 40, \"highest\": \"x\", \"average\": -99, \"low_cut\": -3}", t); fclose(t); output_load(path, &back);
      check("but only what is in range", back.volume == 0 && back.protect && back.highest == -1 && back.average == -30 && back.low_cut == 0);
      snprintf(path, sizeof path, "%s/no/output.json", argv[3]); output_load(path, &back); check("no file: as at first, and it says when it cannot save", back.protect && back.highest == -1 && output_save(path, &o));
      o = (struct sacl_output)SACL_OUTPUT_FIRST; player_output(&o); player_lock(); sacl_board_remove(b, "cleanboost"); player_unlock();
      snprintf(path, sizeof path, "%s/tone.wav", argv[3]); }
    srand(1);
    static const char *const kind[] = { "delay", "equalizer", "looper4", "mixer", "forward", "tuner" };
    for (int i = 0; i < 300; i++) {
        struct sacl_board_pedal p;
        char id[SACL_ID] = "";
        player_lock();
        if (sacl_board_look(b, (uint32_t)rand() % 6, &p)) strcpy(id, p.id);
        switch (rand() % 5) {
        case 0: if (sacl_board_count(b) < 6) sacl_board_add(b, kind[rand() % 6], 0, 0); break;
        case 1: if (*id) sacl_board_remove(b, id); break;
        case 2: if (*id) sacl_board_switch(b, id, rand() % 2); break;
        case 3: if (*id) sacl_board_move(b, id, 0); break;
        default: sacl_board_set(b, "forward", "forward.forward", rand() % 2 ? "On" : "Off");
        }
        player_unlock();
        if (i % 50 == 0) { player_load(path); player_play(i % 100 == 0); }
        player_words(w, sizeof w); player_place(&at, &length); player_peak();
        usleep(2000);
    }
    player_play(1); check("changed all the time, and still playing", until(PLAYER_PLAYING));
    player_play(0); check("stopped", until(PLAYER_STOPPED));
    check("quietly: it fades", abs(last) < 40);
    player_end();
    check("each stream closed", opened == closed);
    sacl_shelf_free(shelf);
    printf("%d failed\n", bad);
    return bad != 0;
}
