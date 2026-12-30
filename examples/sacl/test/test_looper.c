/* SPDX-License-Identifier: GPL-2.0-only
 * test_looper.c - the looper, driven as SACL would. Built with looper.c. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sacl_effect.h"
#include "wav.h"

#define RATE 48000
static const struct sacl_effect *fx;
static void *L;
static int bad;
static void check(const char *what, int ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); bad += !ok; }
static uint32_t id(const char *s)
{
    for (uint32_t i = 0; i < fx->param_count; i++) if (!strcmp(fx->params[i].id, s)) return i;
    printf("no parameter %s\n", s); exit(1);
    return 0;
}
static void set(const char *s, float v) { fx->set(L, id(s), v); }
static float get(const char *s) { return fx->get(L, id(s)); }
static float buf[RATE * 2 * 40];
/* Play n frames of a constant (or a sine: hz) in odd blocks; both channels
   the same, right negated. Returns the last frame's left. */
static double phase;
static float jump, last;
static float play(uint32_t n, float v, double hz)
{
    for (uint32_t i = 0; i < n; i++) {
        float s = hz ? (float)(v * sin(phase)) : v;
        phase += 2 * M_PI * hz / RATE;
        buf[2 * i] = s; buf[2 * i + 1] = -s;
    }
    for (uint32_t i = 0, k; i < n; i += k) {
        k = 1 + (i * 7 + 13) % 509; if (k > n - i) k = n - i;
        fx->process(L, buf + 2 * i, k);
        for (void *old; (old = fx->files->collect(L));) fx->files->unload(old);
    }
    for (uint32_t i = 0; i < n; i++) {
        float d = fabsf(buf[2 * i] - last); if (d > jump) jump = d;
        last = buf[2 * i];
        if (buf[2 * i] != -buf[2 * i + 1]) { bad++; printf("FAIL channels differ\n"); break; }
    }
    return n ? buf[2 * (n - 1)] : 0;
}
static int put(const char *s, const float *x, uint32_t n)
{
    void *p = fx->files->load(L, id(s), x, n);
    if (p && !fx->files->install(L, id(s), p)) { fx->files->unload(p); return 0; }
    return p != 0;
}
static uint32_t take(const char *s, float *x)
{
    uint32_t from = 0, n;
    while ((n = fx->files->save(L, id(s), from, x + 2 * from, 1000)) && n != SACL_CHANGED) from += n;
    return n == SACL_CHANGED ? n : from;
}
static float top(const float *x, uint32_t n) { float m = 0; for (uint32_t i = 0; i < 2 * n; i++) m = fmaxf(m, fabsf(x[i])); return m; }
static uint32_t zeros(const float *x, uint32_t n) { uint32_t z = 0; for (uint32_t i = 0; i < n; i++) z += x[2 * i] == 0; return z; }
static int is(float a, float b) { return fabsf(a - b) < 0.0002f; }
static void fresh(void) { if (L) fx->destroy(L); L = fx->create(RATE, 2); phase = 0; last = 0; }

int main(void)
{
    fx = sacl_effect_entry();
    fresh();
    check("does nothing at first", is(play(1000, 0.25f, 0), 0.25f) && get("length") == 0);

    set("slot1", 2); play(RATE, 0.25f, 0);
    set("slot1", 1); play(1000, 0, 0);
    check("the first recording sets the length", is(get("length"), 1) && get("filled1") == 1);
    check("and plays", is(last, 0.25f));
    play(RATE * 3, 0, 0);
    check("round and round", is(last, 0.25f));

    set("slot2", 2); play(RATE * 3 / 2, 0.125f, 0); set("slot2", 1); play(RATE, 0, 0);
    check("a second slot plays with the first", is(last, 0.375f) && is(get("length"), 1));
    set("slot1", 0); play(1000, 0, 0);
    check("inactive is silent", is(last, 0.125f) && get("filled1") == 1);
    set("slot1", 1); play(1000, 0, 0);
    check("and remembers its loop", is(last, 0.375f));
    set("volume2", 0.5f); play(1000, 0, 0);
    check("volume of one slot", is(last, 0.3125f)); set("volume2", 1);

    set("overdub", 1); set("slot1", 2); play(RATE, 0.0625f, 0); set("slot1", 1); play(1000, 0, 0);
    check("overdub adds", is(last, 0.4375f));
    set("overdub", 0); set("slot1", 2); play(RATE, 0.0625f, 0); set("slot1", 1); play(1000, 0, 0);
    check("without it, a recording replaces", is(last, 0.1875f));

    set("dry", 0); check("direct sound off", is(play(1000, 0.5f, 0), 0.1875f)); set("dry", 1);

    set("clear1", 1); play(1000, 0, 0);
    check("clear empties one slot", is(last, 0.125f) && get("filled1") == 0 && is(get("length"), 1));
    set("slot1", 1); play(RATE, 0, 0);
    check("which is silent all the way round", is(last, 0.125f)); set("slot1", 0);
    set("clear2", 1); play(1000, 0, 0);
    check("clearing the last forgets the length", get("length") == 0 && is(last, 0));
    set("slot3", 2); play(RATE / 2, 0.25f, 0); set("slot3", 1); play(RATE * 2, 0, 0);
    check("so a new one can be of another", is(get("length"), 0.5f) && is(last, 0.25f));
    { float worst = 0; set("slot1", 1); set("slot2", 1); set("slot4", 1); play(RATE, 0, 0);
      for (uint32_t i = 1000; i < RATE; i++) worst = fmaxf(worst, buf[2 * i] - 0.25f);
      check("nothing old comes back in the others", worst < 0.0002f); }

    fresh(); set("slot1", 2); play(100, 0.25f, 0); set("slot1", 1); play(RATE, 0, 0);
    check("a tap still makes a loop of 0.1 s", is(get("length"), 0.1f));
    fresh(); set("slot1", 2); play(RATE * 31, 0.25f, 0);
    check("30 s is the most, then it plays", is(get("length"), 30) && get("slot1") == 1);
    fresh(); set("slot1", 2); set("slot2", 2); play(RATE, 0.25f, 0); set("slot1", 1); play(1000, 0, 0);
    set("slot2", 0); play(1000, 0, 0);
    check("two at once", is(get("length"), 1) && is(last, 0.25f) && get("filled2") == 1);
    fresh(); set("slot1", 2); play(RATE, 0.25f, 0); set("clear1", 1); play(1000, 0, 0);
    check("clear stops a first recording", get("length") == 0 && is(last, 0));

    /* A 100 Hz sine moves at most 0.0066 a frame at 0.5: 1.02 s of it does
       not fit the loop evenly, so a hard joint would jump. */
    fresh(); jump = 0; last = 0;
    set("slot1", 2); play(RATE + 123, 0.5f, 100); set("dry", 0); play(1, 0.5f, 100); jump = 0;
    set("slot1", 1); play(RATE * 3, 0.5f, 100);
    { float seam = 0; for (uint32_t i = RATE; i < RATE * 3; i++) seam = fmaxf(seam, fabsf(buf[2 * i] - buf[2 * i - 2]));
      check("no click where the loop joins", seam < 0.015f); }
    jump = 0; last = buf[2 * (RATE * 3 - 1)];
    set("slot1", 0); play(777, 0, 0); set("slot1", 1); play(5000, 0, 0); set("clear1", 1); play(1000, 0, 0);
    check("nor when a slot goes, comes or is cleared", jump < 0.015f);

    /* ---- Sound files */
    static float w[RATE * 2 * 31];
#define FILL(n, v) for (uint32_t k = 0; k < 2 * (n); k++) w[k] = k % 2 ? -(v) : (v)
    fresh(); set("slot2", 1); FILL(RATE, 0.25f); check("a file is taken", put("file2", w, RATE)); play(RATE * 2, 0, 0);
    { int ok = 1; for (uint32_t i = 400; i < RATE * 2; i++) ok &= is(buf[2 * i], 0.25f);
      check("it sets the length, and plays without a gap", ok && is(get("length"), 1) && get("filled2") == 1); }
    set("slot1", 1); FILL(RATE / 4 + 200, 0.125f); put("file1", w, RATE / 4 + 200); play(RATE, 0, 0); play(RATE, 0, 0);
    { int n = 0; for (uint32_t i = 0; i < RATE; i++) n += is(buf[2 * i], 0.375f);
      check("one of a quarter of the loop, nearly: four times", n > RATE * 9 / 10 && is(get("length"), 1)); }
    FILL(RATE / 3 * 2, 0.125f); put("file1", w, RATE / 3 * 2); play(RATE, 0, 0); play(RATE, 0, 0);
    { int n = 0; for (uint32_t i = 0; i < RATE; i++) n += is(buf[2 * i], 0.375f);
      check("one that does not fit evenly: once, then silence", abs(n - RATE / 3 * 2) < 300); }
    FILL(RATE * 3, 0.125f); put("file1", w, RATE * 3); play(RATE, 0, 0); play(RATE / 2, 0, 0);
    check("a longer one is cut", is(last, 0.375f) && is(get("length"), 1));
    set("overdub", 1); set("slot2", 2); play(RATE, 0.0625f, 0); set("slot2", 1); play(1000, 0, 0);
    check("one can record over a file", is(last, 0.4375f)); set("overdub", 0);

    check("save gives the loop, without volume", (set("volume2", 0), take("save2", w)) == RATE && is(w[2 * 12000], 0.3125f) && is(w[2 * 12000 + 1], -0.3125f));
    check("put back, it is the same", (set("volume2", 1), put("file3", w, RATE)) && (play(1000, 0, 0), take("save3", buf)) == RATE && !memcmp(w, buf, RATE * 8));
    check("an empty slot has nothing to save", get("save4") == 0 && take("save4", w) == 0);
    set("slot2", 2); play(1000, 0, 0); check("nor one that is recording", get("save2") == 0 && take("save2", w) == 0);
    set("slot2", 1); play(1000, 0, 0);
    { float x[512]; uint32_t a1 = fx->files->save(L, id("save2"), 0, x, 256); set("slot2", 2); play(500, 0.1f, 0); set("slot2", 1); play(500, 0, 0);
      check("changed while it is saved: not a mixture", a1 == 256 && fx->files->save(L, id("save2"), 256, x, 256) == SACL_CHANGED); }
    { void *late = fx->files->load(L, id("file1"), w, RATE / 2); int i;
      for (i = 1; i < 5; i++) { char n[20]; sprintf(n, "clear%d", i); set(n, 1); }
      play(1000, 0, 0); set("slot4", 2); play(RATE / 3, 0.2f, 0);
      check("not while the first loop is recorded", !fx->files->install(L, id("file1"), late));
      set("slot4", 1); play(1000, 0, 0);
      check("nor if the loop has another length now", !fx->files->install(L, id("file1"), late)); fx->files->unload(late);
      check("a part recorded, the rest silent, when saved", (set("slot1", 2), play(2000, 0.3f, 0), set("slot1", 1), play(500, 0, 0), take("save1", w)) == RATE / 3 && top(w, RATE / 3) < 0.31f && zeros(w, RATE / 3) > RATE / 3 - 3000); }
    fresh(); FILL(RATE * 31, 0.1f); put("file1", w, RATE * 31); play(10, 0, 0); check("30 s of a file at most", is(get("length"), 30));
    fresh(); set("slot1", 1); play(100, 0, 0); { phase = 0; for (uint32_t k = 0; k < RATE; k++) w[2 * k] = 0.4f * (float)sin(phase), w[2 * k + 1] = -w[2 * k], phase += 2 * M_PI * 100 / RATE; }
    put("file1", w, RATE); play(RATE + 777, 0, 0); jump = 0; put("file1", w, RATE); play(RATE, 0, 0);
    check("no click when a playing slot gets another file", jump < 0.012f);
    check("silly files", !fx->files->load(L, id("file1"), w, 0) && !fx->files->load(L, 0, w, 10) && put("file1", w, 1));

    { struct wav r; struct wav_out o; const char *f = "/tmp/sacl-test.wav"; float worst = 0;
      for (uint32_t k = 0; k < 44100; k++) w[2 * k] = 0.5f * (float)sin(2 * M_PI * 440 * k / 44100), w[2 * k + 1] = 0.25f;
      check("a WAV file is written and read", !wav_begin(&o, f, 44100, 2) && !wav_more(&o, w, 44100) && !wav_end(&o, 1) && !wav_read(f, 44100, 2, 1 << 20, &r) && r.count == 44100 && !r.cut);
      for (uint32_t k = 0; k < 88200; k++) worst = fmaxf(worst, fabsf(r.frames[k] - w[k])); check("the same sound", worst < 0.00002f); free(r.frames);
      check("at another rate", !wav_read(f, 48000, 1, 1 << 20, &r) && r.count == 48000);
      worst = 0; for (uint32_t k = 100; k < 47900; k++) worst = fmaxf(worst, fabsf(r.frames[k] - (0.125f + 0.25f * (float)sin(2 * M_PI * 440 * k / 48000)))); check("and one channel: still the same tone", worst < 0.001f); free(r.frames);
      check("cut where it is told", !wav_read(f, 48000, 2, 1000, &r) && r.count == 1000 && r.cut); free(r.frames);
      check("giving up leaves the old file", !wav_begin(&o, f, 8000, 1) && !wav_more(&o, w, 10) && !wav_end(&o, 0) && !wav_read(f, 44100, 2, 1 << 20, &r) && r.count == 44100); free(r.frames);
      /* Damaged files: every byte of the head changed, and cut anywhere. */
      FILE *g = fopen(f, "rb"); unsigned char all[300]; size_t n = fread(all, 1, 300, g); fclose(g); int ok = n == 300;
      for (int k = 0; k < 44 * 256 + 300; k++) {
          size_t size = k < 44 * 256 ? 300 : (size_t)(k - 44 * 256); unsigned char was = all[k / 256 % 44];
          if (k < 44 * 256) all[k / 256] = (unsigned char)k;
          g = fopen(f, "wb"); fwrite(all, 1, size, g); fclose(g); if (k < 44 * 256) all[k / 256] = was;
          if (!wav_read(f, 48000, 2, 48000, &r)) { ok &= r.count > 0 && r.count <= 48000; free(r.frames); }
      }
      check("damaged files do no harm", ok); remove(f); }

    /* Anything at all, in any order: nothing out of range, no crash. */
    fresh(); srand(1);
    int wild = 0;
    FILL(9000, 0.1f);
    for (int i = 0; i < 20000; i++) {
        fx->set(L, (uint32_t)rand() % (fx->param_count + 2), i % 97 ? (float)(rand() % 5) - 1 : NAN);
        if (i % 50 == 0) put(i % 100 ? "file1" : "file3", w, 1 + (uint32_t)rand() % 9000);
        if (i % 30 == 0) take("save1", w);
        play((uint32_t)rand() % 700, 0.1f, 330);
        if (get("position") < 0 || get("position") >= 1 || get("length") > 30 || !(fabsf(last) < 8)) wild++;
    }
    check("20000 random changes", !wild);
    fx->destroy(L);
    check("refuses 3 channels and rate 0", !fx->create(RATE, 3) && !fx->create(0, 2));
    printf("%d failed\n", bad);
    return bad != 0;
}
