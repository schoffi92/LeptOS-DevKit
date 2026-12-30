/* SPDX-License-Identifier: GPL-2.0-only
 * test_board.c - boards, pedal packs and JSON:
 * test_board PEDALS CACHE BOARDS TMP [thread]
 * PEDALS has .saclpedal files with effects for this machine; "thread": only
 * what the thread checker is for. With SACL_CELL, the path of tools/cell.c's
 * program, every effect gets a process of its own. CACHE "-": the effects are
 * linked to this program. */
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "atom.h"
#include "board.h"
#include "json.h"
#include "pack.h"
#include "wav.h"

#define RATE 48000
static int bad;
static char told[4000];
static float x[RATE * 4], was[RATE * 4];
static struct sacl_shelf *shelf;
static struct sacl_board *B;
static uint32_t sent, closed;
static char channel_name[64];
static const char *tmp;

static void check(const char *what, int ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); if (!ok && told[0]) printf("  told: %s\n", told); bad += !ok; }
static void say(void *u, const char *w) { (void)u; if (strlen(told) + strlen(w) + 2 < sizeof told) { strcat(told, w); strcat(told, "\n"); } }
static void channel(void *u, const char *id, const char *name, const float *f, uint32_t n) { (void)u; (void)id; (void)f; snprintf(channel_name, sizeof channel_name, "%s", name); sent += n; closed += !n; }
static const struct sacl_board_to to = { 0, say, channel };
static void fresh(void) { sacl_board_free(B); B = sacl_board_new(shelf, RATE, 2, &to); told[0] = 0; }
static int is(const char *got, const char *want) { int same = want ? got && !strcmp(got, want) : !got; if (!same) printf("  got: %s\n", got ? got : "(fine)"); return same; }
static float rnd(void) { return (float)rand() / (float)RAND_MAX * 2 - 1; }
static void noise(uint32_t n, float a) { for (uint32_t i = 0; i < 2 * n; i++) x[i] = a * rnd(); memcpy(was, x, sizeof was); }
static void run(uint32_t n) { for (uint32_t i = 0, k; i < n; i += k) { k = 1 + (i * 7 + 13) % 709; if (k > n - i) k = n - i; sacl_board_process(B, x + 2 * i, k); sacl_board_tidy(B); } }
static float top(uint32_t from, uint32_t end) { float m = 0; for (uint32_t i = 2 * from; i < 2 * end; i++) m = fmaxf(m, fabsf(x[i])); return m; }
static const char *open_text(const char *s) { return sacl_board_open(B, s, strlen(s)); }
#define PEDAL(id, name, more) "{\"id\":\"" id "\",\"pedal\":\"" name "\",\"version\":\"1.0\",\"on\":true" more "}"
#define BOARD(list) "{\"format\":1,\"kind\":\"board\",\"name\":\"Test\",\"pedals\":[" list "]}"

/* ---- JSON ---------------------------------------------------------------- */

static int json_same(const char *in, const char *want)
{
    struct json *j = json_read(in, strlen(in), 0);
    char *s = j ? json_print(j) : 0;
    int ok = want ? s && !strcmp(s, want) : !j;
    if (!ok) printf("  %s -> %s\n", in, s ? s : "(none)");
    free(s);
    json_free(j);
    return ok;
}

static void json(void)
{
    check("json: values", json_same(" [1, -2.5, 1e3 ,true,false, null,\"a\"]", "[\n  1,\n  -2.5,\n  1000,\n  true,\n  false,\n  null,\n  \"a\"\n]\n") && json_same("{}", "{}\n") && json_same("0.7", "0.7\n"));
    check("json: letters", json_same("\"\\u00e9 \\ud83c\\udfb8 \\\"\\\\\\n\"", "\"\303\251 \360\237\216\270 \\\"\\\\\\u000a\"\n"));
    static const char *const wrong[] = { "", "{", "[1,]", "{\"a\"}", "{\"a\":1,}", "{\"a\":1,\"a\":2}", "\"abc", "\"\\", "\"\\u12", "\"\\ud800x\"", "\"\\u0000\"", "1 2", "+1", ".5", "1e999", "tru", "[1 2]", "\"\\x\"", "\"\n\"", "nan", "--1" };
    int ok = 1;
    for (size_t i = 0; i < sizeof wrong / sizeof *wrong; i++) ok &= json_same(wrong[i], 0);
    char deep[200]; memset(deep, '[', sizeof deep); deep[199] = 0; ok &= json_same(deep, 0);
    check("json: what is none is refused", ok);
}

/* Bytes changed at random: nothing may go wrong (the address checker looks),
   and what is still JSON reads the same when it is written and read again. */
static void fuzz(const char *pedals, const char *board)
{
    const char *why;
    char path[600];
    size_t n, size;
    int good = 0, ok = 1;
    unsigned char *text = file_read(board, 1 << 20, &n, &why), *b = malloc(n + 1);
    for (int i = 0; i < 20000; i++) {
        memcpy(b, text, n);
        size_t end = i % 4 ? n : (size_t)rand() % n;
        for (int k = rand() % 4; k >= 0; k--) b[(size_t)rand() % n] = "\"\\{}[],:0u\n-e\377"[rand() % 15];
        char *copy = malloc(end + 1); memcpy(copy, b, end);     /* its very end is watched */
        copy = realloc(copy, end ? end : 1);
        struct json *j = json_read(copy, end, 0);
        free(copy);
        if (!j) continue;
        good++;
        char *s = json_print(j), *t = 0;
        struct json *k = json_read(s, strlen(s), 0);
        if (k) t = json_print(k);
        ok &= t && !strcmp(s, t);
        if (i % 20 == 0) sacl_board_open(B, s, strlen(s));
        free(s); free(t); json_free(j); json_free(k);
    }
    printf("  %d of 20000 were still JSON\n", good);
    check("json: 20000 damaged boards", ok && good > 100);
    free(b); free(text);

    snprintf(path, sizeof path, "%s/cleanboost.saclpedal", pedals);
    unsigned char *whole = file_read(path, 1 << 26, &size, &why);
    int opened = 0, got = 0;
    for (int i = 0; i < 4000; i++) {
        size_t end = i % 5 ? size : (size_t)rand() % size;
        unsigned char *c = malloc(end ? end : 1);
        memcpy(c, whole, end);
        /* mostly in the list at the end, where the numbers are */
        for (int k = rand() % 6; end && k >= 0; k--) c[rand() % 2 ? end - 1 - (size_t)rand() % (end < 400 ? end : 400) : (size_t)rand() % end] = (unsigned char)(rand() % 3 ? rand() : 255);
        struct pack p;
        if (pack_from(&p, c, end)) continue;
        opened++;
        static const char *const in[] = { "pedal.json", "face.png", "effects/boost.saclfx", "LICENSE" };
        for (int k = 0; k < 4; k++) { size_t z; unsigned char *d = pack_get(&p, in[k], &z); got += d != 0; free(d); }
        pack_close(&p);
    }
    free(whole);
    printf("  %d of 4000 opened, %d files came out\n", opened, got);
    check("pack: 4000 damaged packs", opened > 100);
}

/* ---- Boards ---------------------------------------------------------------- */

static void boards(const char *folder)
{
    char path[600];
    static const char *const names[] = { "guitar", "two-ways", "voice" };
    for (int i = 0; i < 3; i++) {
        const char *why;
        size_t n;
        snprintf(path, sizeof path, "%s/%s.saclboard", folder, names[i]);
        unsigned char *t = file_read(path, 1 << 20, &n, &why);
        fresh();
        why = t ? sacl_board_open(B, (char *)t, n) : why;
        char *one = sacl_board_text(B), *two;
        int quiet = !told[0];
        fresh(); open_text(one); two = sacl_board_text(B);
        noise(RATE, 0.3f); run(RATE);
        char what[80]; snprintf(what, sizeof what, "board: %s opens, runs, and is the same saved twice", names[i]);
        check(what, is(why, 0) && quiet && !strcmp(one, two) && top(0, RATE) < 4 && top(RATE / 2, RATE) > 0.01f);
        if (!i) check("board: its settings are in it", strstr(one, "\"eq.hz4k\": 3") && strstr(one, "\"looper.volume2\": 0.8") && strstr(one, "\"octave.octave\": \"1 down\"") && strstr(one, "\"forward.to\": \"Both\"") && !strstr(one, "forward.forward\""));
        free(one); free(two); free(t);
    }

    fresh(); noise(RATE, 1); run(RATE); check("board: empty, the sound goes through", !memcmp(x, was, RATE * 8));
    fresh(); check("board: what is none", is(open_text("[1]"), "it is not a board of format 1") && is(open_text("{"), "it is not a board: a name is missing") &&
        is(open_text(BOARD(PEDAL("a", "equalizer", "") "," PEDAL("a", "equalizer", ""))), "two of its pedals have the same id") &&
        is(open_text(BOARD(PEDAL("a", "equalizer", ",\"in\":[\"b\"]"))), "a: nothing before it is called b") &&
        is(open_text(BOARD(PEDAL("a", "equalizer", ",\"in\":[null,null]"))), "a pedal has fewer inputs than cables") &&
        is(open_text(BOARD(PEDAL("a", "equalizer", ",\"in\":[\"input:2\"]"))), "a: the board has one input") &&
        is(open_text(BOARD(PEDAL("../a", "equalizer", ""))), "a pedal's id or name is not valid") && sacl_board_count(B) == 0);
    check("board: wrong settings are left out, and it says which", is(open_text(BOARD(PEDAL("e", "equalizer", ",\"settings\":{\"eq.hz63\":99,\"eq.hz64\":1,\"eq.hz125\":3,\"eq.bypass\":\"Maybe\"}") "," PEDAL("f", "forward", ",\"settings\":{\"forward.forward\":\"On\"}"))), 0) &&
        !strcmp(told, "e: eq.hz63: the number is outside its range\ne: eq.hz64: no such setting\ne: eq.bypass: no such choice\nf: forward.forward: a board never starts it by itself\n"));
    { float v; check("board: and the good ones are taken", sacl_board_get(B, "e", "eq.hz125", &v) && v == 3 && sacl_board_get(B, "f", "forward.forward", &v) && v == 0); }

    fresh();
    { const char *text = BOARD(PEDAL("b", "cleanboost", ",\"settings\":{\"boost.gain\":6.0206}") "," PEDAL("z", "fuzz", ",\"settings\":{\"fuzz.dirt\":[1,2]}") "," PEDAL("c", "cleanboost", ",\"in\":[\"z:2\"],\"settings\":{\"boost.gain\":6.0206}"));
      int ok = is(open_text(text), 0) && !strcmp(told, "z: fuzz: it is not installed\n");
      for (int i = 0; i < 2 * RATE; i++) x[i] = 0.1f; run(RATE);
      char *s = sacl_board_text(B); struct sacl_board_pedal p;
      check("board: a missing pedal lets the sound through, and keeps its settings", ok && fabsf(x[RATE] - 0.4f) < 1e-4f && strstr(s, "\"fuzz.dirt\"") && sacl_board_look(B, 1, &p) && !p.pedal);
      free(s); }

    /* Two ways that meet: the limiter on one of them is 72 frames late. */
    fresh(); check("ways: opened", is(open_text(BOARD(PEDAL("s", "splitter", "") "," PEDAL("l", "limiter", ",\"in\":[\"s:2\"]") "," PEDAL("m", "mixer", ",\"in\":[\"s\",\"l\"],\"settings\":{\"mix.volume1\":1,\"mix.volume2\":1}"))), 0));
    noise(RATE, 0.4f); run(RATE);
    { float off = 0; for (int i = 0; i < 2 * (RATE - 72); i++) off = fmaxf(off, fabsf(x[i + 144] - 2 * was[i])); check("ways: they meet at the same time", sacl_board_latency(B) == 72 && off < 1e-6f); }
    check("ways: switched off, it is not late any more", is(sacl_board_switch(B, "l", 0), 0) && (run(RATE), noise(RATE, 0.4f), run(RATE), 1) && sacl_board_latency(B) == 0 && fabsf(x[RATE] - 2 * was[RATE]) < 1e-6f);
    check("ways: no pedal before what it listens to", is(sacl_board_move(B, "m", 0), "m: nothing before it is called s") && is(sacl_board_move(B, "s", 2), "l: nothing before it is called s") && is(sacl_board_cable(B, "l", 0, "m"), "l: nothing before it is called m") && is(sacl_board_cable(B, "l", 1, "s"), "it has no such input") && is(sacl_board_cable(B, "l", 0, "s:3"), "l: no such output of s"));
    check("ways: a mixer that is off lets the first through", is(sacl_board_cable(B, "m", 1, 0), 0) && is(sacl_board_switch(B, "m", 0), 0) && (run(RATE), noise(RATE, 0.4f), run(RATE), !memcmp(x, was, RATE * 8)));
    check("ways: the splitter taken away, its listeners hear the input", is(sacl_board_remove(B, "s"), 0) && sacl_board_count(B) == 2 && (run(RATE), noise(RATE, 0.4f), run(RATE), !memcmp(x, was, RATE * 8)));
    { char *s = sacl_board_text(B); check("ways: and so it is saved", strstr(s, "\"in\": [\"input\"]") && strstr(s, "\"in\": [\"input\", null]")); free(s); }

    /* Changes while it plays: no clicks, and the others keep what they have. */
    fresh(); open_text(BOARD(PEDAL("l", "looper4", "") "," PEDAL("b", "cleanboost", "")));
    for (int i = 0; i < 2 * RATE; i++) x[i] = 0.25f * (float)sin(2 * M_PI * 100 * (i / 2) / RATE);
    memcpy(was, x, sizeof was);
    check("looper: records", is(sacl_board_set(B, "l", "looper.slot1", "Recording"), 0) && (run(RATE), is(sacl_board_set(B, "l", "looper.slot1", "Active"), 0)));
    { float step = 0, last = 0, least = 1; int ok = 1;
      for (int i = 0; i < 40; i++) {
          memset(x, 0, sizeof x); run(RATE / 10);
          for (int k = 0; k < RATE / 10; k++) { if (i || k) step = fmaxf(step, fabsf(x[2 * k] - last)); last = x[2 * k]; }
          least = fminf(least, top(RATE / 20, RATE / 10));
          switch (i % 5) {
          case 0: ok &= is(sacl_board_add(B, "equalizer", 0, (uint32_t)i % 3), 0); break;
          case 1: ok &= is(sacl_board_move(B, "l", 2), 0); break;
          case 2: ok &= is(sacl_board_switch(B, "b", 0), 0); break;
          case 3: ok &= is(sacl_board_remove(B, "equalizer"), 0) & is(sacl_board_switch(B, "b", 1), 0); break;
          default: ok &= is(sacl_board_move(B, "l", 0), 0);
          }
      }
      printf("  steepest %.4f, quietest %.2f\n", step, least);
      check("changes while it plays: no clicks, and the loop goes on", ok && step < 0.25f * 0.0131f * 1.6f && least > 0.24f); }
    check("looper: slot 1 is not saved", sacl_board_unsaved(B, "l"));
    { char path2[600]; struct wav w = { 0 }; snprintf(path2, sizeof path2, "%s/loop.wav", tmp);
      int ok = is(sacl_board_save(B, "l", "looper.save1", path2), 0) && !wav_read(path2, 0, 0, RATE * 9, &w) && w.count == RATE;
      check("looper: saved, and loaded into another slot", ok && is(sacl_board_set(B, "l", "looper.file2", path2), 0) && is(sacl_board_save(B, "l", "looper.save3", path2), "there is nothing to save now")); free(w.frames);
      check("looper: nothing is unsaved then", !sacl_board_unsaved(B, "l"));
      sacl_board_set(B, "l", "looper.slot2", "Active"); check("nor by playing it", !sacl_board_unsaved(B, "l"));
      sacl_board_set(B, "l", "looper.slot3", "Recording"); run(RATE); sacl_board_set(B, "l", "looper.slot3", "Active"); run(RATE);
      check("but slot 3 is, once recorded", sacl_board_unsaved(B, "l"));
      check("until a file takes its place", is(sacl_board_set(B, "l", "looper.file3", path2), 0) && !sacl_board_unsaved(B, "l"));
      char *s = sacl_board_text(B); check("looper: the file is in the board, the recording is not", strstr(s, "looper.file2") && !strstr(s, "slot1")); fresh();
      int again = is(open_text(s), 0) && !told[0]; float v = 0; run(256); check("looper: and opened with it", again && sacl_board_get(B, "l", "looper.length", &v) && fabsf(v - 1) < 0.01f); free(s); }

    /* What a pedal does wrong. */
    fresh(); open_text(BOARD(PEDAL("t", "trouble", "") "," PEDAL("b", "cleanboost", "")));
    { struct sacl_board_pedal p; sacl_board_set(B, "t", "trouble.invalid", "1"); noise(RATE, 0.5f); run(RATE);
      check("trouble: muted, and the board goes on", sacl_board_look(B, 0, &p) && p.fault == SACL_INVALID && top(1000, RATE) == 0 && sacl_board_look(B, 1, &p) && p.fault == SACL_FINE);
      sacl_board_set(B, "t", "trouble.behave", "1"); sacl_board_revive(B, "t"); noise(RATE, 0.5f); run(RATE); check("trouble: revived", sacl_board_look(B, 0, &p) && p.fault == SACL_FINE && !memcmp(x, was, RATE * 8));
      sacl_board_watch(B, 1); sacl_board_set(B, "t", "trouble.slow", "1"); noise(RATE / 4, 0.5f); run(RATE / 4); check("trouble: too slow is muted, too", sacl_board_look(B, 0, &p) && p.fault == SACL_TOO_SLOW); }

    /* What is sent elsewhere. */
    fresh(); sent = closed = 0; open_text(BOARD(PEDAL("f", "forward", ",\"settings\":{\"forward.name\":\"Guitar\",\"forward.to\":\"Both\"}")));
    { char p1[600], p2[620]; snprintf(p1, sizeof p1, "%s/fwd", tmp); snprintf(p2, sizeof p2, "%s/fwd.wav", tmp); struct wav w = { 0 };
      sacl_board_set(B, "f", "forward.file", p1); sacl_board_set(B, "f", "forward.forward", "On"); noise(RATE, 0.5f); run(RATE);
      int on = sent == RATE && !strcmp(channel_name, "Guitar") && access(p2, F_OK) != 0; sacl_board_switch(B, "f", 0); run(RATE / 10);
      check("forward: to its channel and its file, complete when it is switched off", on && closed == 1 && !wav_read(p2, 0, 0, RATE * 9, &w) && w.count == RATE); free(w.frames); }

    fresh();
    { int n = 0; while (!sacl_board_add(B, "cleanboost", 0, 99)) n++; struct sacl_board_pedal p; sacl_board_look(B, 1, &p); check("board: 32 pedals and no more, each with a name", n == 32 && !strcmp(p.id, "cleanboost-2") && is(sacl_board_add(B, "cleanboost", 0, 0), "the board is full")); }
    noise(RATE, 1); run(RATE); check("board: 32 boosts at 0 dB change nothing", !memcmp(x, was, RATE * 8));
    fresh(); check("board: no such pedal", is(sacl_board_add(B, "../../x", 0, 0), "../../x: it is not installed") && is(sacl_board_set(B, "a", "b.c", "1"), "no such pedal on the board"));
}

/* ---- Random changes, with the sound in a thread of its own ------------------ */

static atom_int stop;
static atom_uint blocks;
static void *sound(void *arg)
{
    float s[512];
    (void)arg;
    while (!stop) {
        for (int i = 0; i < 512; i++) s[i] = 0.2f * (float)((i * 37) % 101 - 50) / 50;
        sacl_board_process(B, s, 256);
        for (int i = 0; i < 512; i++) if (!isfinite(s[i])) { printf("FAIL a bad number came out\n"); exit(1); }
        blocks = blocks + 1;
        usleep(200);            /* as it would wait for the sound card */
    }
    return 0;
}

static void both(unsigned seed)
{
    static const char *const pedal[] = { "cleanboost", "equalizer", "limiter", "splitter", "mixer", "delay", "compressor", "noisegate", "octaver", "looper4", "tuner", "forward" };
    pthread_t t;
    char path[600];
    int done = 0, refused = 0, same = 1;
    srand(seed);
    fresh();
    stop = 0; blocks = 0;
    pthread_create(&t, 0, sound, 0);
    snprintf(path, sizeof path, "%s/r%u", tmp, seed);
    for (int i = 0; i < 1500; i++) {
        uint32_t n = sacl_board_count(B);
        struct sacl_board_pedal p = { 0 }, q = { 0 };
        const char *why = 0;
        char from[64], value[700];
        if (n) { sacl_board_look(B, (uint32_t)rand() % n, &p); sacl_board_look(B, (uint32_t)rand() % n, &q); }
        int what = n < 3 ? 0 : rand() % 12;
        if (what == 0) why = sacl_board_add(B, pedal[rand() % 12], 0, (uint32_t)rand() % (n + 1));
        else if (what == 1 && n > 8) why = sacl_board_remove(B, p.id);
        else if (what == 2) why = sacl_board_move(B, p.id, (uint32_t)rand() % n);
        else if (what == 3) why = sacl_board_switch(B, p.id, rand() % 2);
        else if (what == 4) { snprintf(from, sizeof from, "%s:%d", q.id, 1 + rand() % 2); why = sacl_board_cable(B, p.id, (uint32_t)rand() % 2, rand() % 5 ? from : 0); }
        else if (what == 5 && i % 10 == 0) {
            char *s = sacl_board_text(B), *u;
            why = sacl_board_open(B, s, strlen(s));
            u = sacl_board_text(B);
            same &= !why && !strcmp(s, u);
            free(s); free(u);
        } else for (uint32_t e = 0; e < p.pedal->effects; e++) {
            const struct sacl_param *f = &p.pedal->chain[e].fx->params[(uint32_t)rand() % p.pedal->chain[e].fx->param_count];
            snprintf(from, sizeof from, "%s.%s", p.pedal->chain[e].id, f->id);
            snprintf(value, sizeof value, "%g", f->flags & SACL_WHOLE ? f->min + rand() % (int)(f->max - f->min + 1) : f->min + (f->max - f->min) * (float)(rand() % 100) / 100);
            if (f->flags & SACL_TEXT) snprintf(value, sizeof value, "%s", strstr(f->id, "file") ? path : "a name");
            if (!(f->flags & (SACL_FILE | SACL_OUTPUT | SACL_SAVE))) why = sacl_board_set(B, p.id, from, value);
        }
        if (why) refused++; else done++;
        sacl_board_tidy(B);
        if (i % 8 == 0) usleep(1000);
    }
    stop = 1;
    pthread_join(t, 0);
    printf("  %d changes, %d refused, %u blocks\n", done, refused, (unsigned)blocks);
    check("1500 random changes while another thread plays", done > 800 && blocks > 100 && same);
}

/* An effect crashes, or gets stuck: the others go on, and it can come back. */
static void cells(const char *cache)
{
    struct sacl_board_pedal p;
    char path[600];
    static const char *const way[] = { "crash", "stuck" };
    for (int i = 0; i < 2; i++) {
        fresh(); open_text(BOARD(PEDAL("g", "cleanboost", ",\"settings\":{\"boost.gain\":6}") "," PEDAL("t", "trouble", "") "," PEDAL("l", "looper4", "")));
        for (int k = 0; k < 2 * RATE; k++) x[k] = 0.25f * (float)sin(2 * M_PI * 100 * (k / 2) / RATE);
        sacl_board_set(B, "l", "looper.slot1", "Recording"); run(RATE); sacl_board_set(B, "l", "looper.slot1", "Active");
        memset(x, 0, sizeof x); run(RATE); memset(x, 0, sizeof x); run(RATE); memcpy(was, x, sizeof was);
        sprintf(path, "trouble.%s", way[i]); sacl_board_set(B, "t", path, "1");
        for (int k = 0; k < 2 * RATE; k++) x[k] = 0.1f;
        run(RATE);
        float off = 0; int first = -1, last = -1;
        for (int k = 0; k < 2 * RATE; k++) { float d = fabsf(x[k] - was[k]); if (d > 1e-5f) { if (first < 0) first = k / 2; last = k / 2; } off = fmaxf(off, d); }
        if (first >= 0) printf("  off by %f, from frame %d to %d\n", off, first, last);
        check(i ? "stuck: it is killed, and says so" : "crash: it says so", sacl_board_look(B, 1, &p) && p.fault == (i ? SACL_STUCK : SACL_CRASHED));
        check(i ? "stuck: the loop after it goes on, to the sample" : "crash: the loop after it goes on, to the sample", off < 1e-5f && top(0, RATE) > 0.4f);
        sacl_board_set(B, "t", "trouble.loud", "1");
        char *s = sacl_board_text(B); check("and the board can be saved", s && strstr(s, "\"trouble\"")); free(s);
        check("clicked: it is back", is(sacl_board_revive(B, "t"), 0) && sacl_board_look(B, 1, &p) && p.fault == SACL_FINE);
        for (int k = 0; k < 2 * RATE; k++) x[k] = 0.1f;
        run(RATE); check("and heard", top(RATE / 2, RATE) > 0.5f);
    }
#ifdef __LeptOS__
    (void)cache;                /* (what follows needs pkill, and a pack that is broken) */
#else
    /* One with settings, words and a file comes back with them. */
    { struct wav_out o; float v, w; char s[64] = "";
      fresh(); open_text(BOARD(PEDAL("l", "looper4", "") "," PEDAL("f", "forward", "")));
      snprintf(path, sizeof path, "%s/cell.wav", tmp); noise(RATE, 0.3f); wav_begin(&o, path, RATE, 2); wav_more(&o, x, RATE); wav_end(&o, 1);
      sacl_board_set(B, "l", "looper.volume2", "0.75"); sacl_board_set(B, "l", "looper.file2", path); sacl_board_set(B, "f", "forward.name", "Guitar"); run(1000);
      snprintf(s, sizeof s, "pkill -KILL -P %d -f '[s]acl-cell '", (int)getpid());
      const int n = system(s); run(1000);
      check("killed from outside: both say so", !n && sacl_board_look(B, 0, &p) && p.fault == SACL_CRASHED && sacl_board_look(B, 1, &p) && p.fault == SACL_CRASHED);
      check("both are back", is(sacl_board_revive(B, "l"), 0) && is(sacl_board_revive(B, "f"), 0)); run(1000);
      check("with setting, file and words", sacl_board_get(B, "l", "looper.volume2", &v) && v == 0.75f && sacl_board_get(B, "l", "looper.filled2", &w) && w == 1 && sacl_board_words(B, "f", "forward.name", s, sizeof s) && !strcmp(s, "Guitar")); }
    /* One that crashes as soon as it is loaded. */
    snprintf(path, sizeof path, "%s/../bad", cache);
    struct sacl_shelf *bad_ones = sacl_shelf_new(path, cache);
    const char *why = 0;
    sacl_shelf_cells(bad_ones, getenv("SACL_CELL"));
    check("a library that crashes when it is loaded", !sacl_shelf_find(bad_ones, "cleanboost", &why) && is(why, "an effect's library does not load"));
    sacl_shelf_free(bad_ones);
#endif
}

int main(int argc, char **argv)
{
    if (argc < 5) return 2;
    tmp = argv[4];
    shelf = sacl_shelf_new(argv[1], strcmp(argv[2], "-") ? argv[2] : 0);
    if (getenv("SACL_CELL")) { sacl_shelf_cells(shelf, getenv("SACL_CELL")); if (argc == 5) cells(argv[2]); }
    fresh();
    if (argc == 5) {
        char path[600];
        json();
        boards(argv[3]);
        snprintf(path, sizeof path, "%s/guitar.saclboard", argv[3]);
        fresh();
        fuzz(argv[1], path);
    }
    if (chdir(tmp)) return 2;           /* (Forward writes where one is) */
    both(1); both(2);
    sacl_board_free(B);
    sacl_shelf_free(shelf);
    printf("%d failed\n", bad);
    return bad != 0;
}
