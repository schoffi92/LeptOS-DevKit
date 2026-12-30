/* SPDX-License-Identifier: GPL-2.0-only
 * test_effects.c - the noise gate, compressor, delay and limiter:
 * test_effects FOLDER_WITH_THEIR_SO_FILES */
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sacl_effect.h"

#define RATE 48000
static const struct sacl_effect *fx;
static void *S;
static float b[RATE * 8], was[RATE * 8];
static int bad;
static void check(const char *what, int ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); bad += !ok; }
static void load(const char *dir, const char *id)
{
    char p[512];
    snprintf(p, sizeof p, strcmp(dir, "-") ? "%s/%s.so" : "%.0s%s.so", dir, id);     /* (-: linked to this) */
    void *l = dlopen(p, RTLD_NOW);
    const struct sacl_effect *(*e)(void) = 0;
    if (l) *(void **)&e = dlsym(l, "sacl_effect_entry");
    if (!e) { printf("FAIL %s\n", dlerror()); exit(1); }
    fx = e();
    S = fx->create(RATE, 2);
}
static uint32_t id(const char *s)
{
    for (uint32_t i = 0; i < fx->param_count; i++) if (!strcmp(fx->params[i].id, s)) return i;
    printf("FAIL no %s\n", s);
    exit(1);
    return 0;
}
static void set(const char *s, float v) { fx->set(S, id(s), v); }
static float get(const char *s) { return fx->get(S, id(s)); }
static float rnd(void) { return (float)rand() / (float)RAND_MAX * 2 - 1; }
static void noise(uint32_t n, float a) { for (uint32_t i = 0; i < 2 * n; i++) b[i] = a * rnd(); }
static void tone(uint32_t n, float hz, float a) { for (uint32_t i = 0; i < n; i++) b[2 * i] = b[2 * i + 1] = a * (float)sin(2 * M_PI * hz * i / RATE); }
static void run(uint32_t n) { for (uint32_t i = 0, k; i < n; i += k) { k = 1 + (i * 7 + 13) % 509; if (k > n - i) k = n - i; fx->process(S, b + 2 * i, k); } }
static float top(uint32_t from, uint32_t to) { float m = 0; for (uint32_t i = 2 * from; i < 2 * to; i++) m = fmaxf(m, fabsf(b[i])); return m; }
static int near(float x, float y, float e) { return fabsf(x - y) <= e; }
static float dB(float x) { return 20 * log10f(x); }
static void again(void) { fx->destroy(S); S = fx->create(RATE, 2); }

/* For all of them: anything goes in, and what comes out stays sane. */
static void rough(const char *name, float most)
{
    char what[80];
    int ok = 1;
    srand(5);
    for (int i = 0; i < 3000; i++) {
        uint32_t c = 1 + (uint32_t)rand() % 700, p = (uint32_t)rand() % fx->param_count;
        fx->set(S, p, i % 50 ? fx->params[p].min + (fx->params[p].max - fx->params[p].min) * (rnd() * 0.6f + 0.5f) : NAN);
        noise(c, i % 3 ? 1 : 0.001f);
        if (i % 97 == 0) b[rand() % (int)(2 * c)] = i % 2 ? NAN : INFINITY;
        int dirty = i % 97 == 0;
        fx->process(S, b, c);
        if (!dirty) ok &= top(0, c) <= most;        /* false for NaN, too */
        for (uint32_t k = 0; !dirty && k < 2 * c; k++) ok &= isfinite(b[k]) != 0;
        for (uint32_t k = 0; k < fx->param_count; k++) ok &= fx->get(S, k) >= fx->params[k].min && fx->get(S, k) <= fx->params[k].max;
    }
    snprintf(what, sizeof what, "%s: 3000 random changes, with bad numbers between", name);
    check(what, ok);
    ok = 1;
    for (uint32_t r = 8000; r <= 192000; r *= 2) for (uint32_t ch = 1; ch <= 2; ch++) {
        void *s = fx->create(r, ch);
        noise(RATE, 0.5f);
        for (uint32_t k = 0; k + 500 <= RATE; k += 500) fx->process(s, b + k * ch, 500);
        ok &= top(0, RATE / 2) <= most;
        fx->destroy(s);
    }
    snprintf(what, sizeof what, "%s: at 8 to 192 kHz, mono and stereo; no other", name);
    check(what, ok && !fx->create(100, 2) && !fx->create(RATE, 3));
}

int main(int argc, char **argv)
{
    if (argc != 2) return 2;

    /* ---- Gate */
    load(argv[1], "gate");
    tone(RATE, 220, 0.1f); run(RATE); memcpy(was, b, sizeof was);
    tone(RATE, 220, 0.1f); memcpy(was, b, sizeof was); run(RATE);
    check("gate: open, it changes nothing, bit for bit", !memcmp(was, b, RATE * 8) && get("open") == 1);
    tone(RATE, 220, 0.0015f); run(RATE);
    check("gate: under -50 dB it closes to silence", top(RATE / 2, RATE) == 0 && get("open") == 0);
    { int first = 0;
      tone(RATE, 220, 0.002f); run(RATE); for (int i = 0; i < 2 * RATE; i++) b[i] = i < RATE ? 0 : 0.1f; run(RATE);
      for (int i = RATE; i < 2 * RATE; i += 2) if (b[i] >= 0.1f) { first = (i - RATE) / 2; break; }
      float step = 0; for (int i = 1; i < RATE; i++) step = fmaxf(step, fabsf(b[2 * i] - b[2 * i - 2]));
      check("gate: open again within 1 ms, without a click", first > 0 && first <= 50 && step < 0.1f / 40); }
    { memset(b, 0, sizeof b); for (int i = 0; i < 2 * 4800; i++) b[i] = i % 4 < 2 ? 0.1f : -0.1f; for (int i = 2 * 4800; i < 2 * RATE; i++) b[i] = i % 4 < 2 ? 0.0005f : -0.0005f;
      run(RATE); int full = 0, gone = 0;
      for (int i = 4800; i < RATE; i++) { if (fabsf(b[2 * i]) >= 0.0005f) full = i - 4800; if (fabsf(b[2 * i]) > 0.0005f * 0.0011f) gone = i - 4800; }
      printf("  full for %.1f ms more, 60 dB down after %.1f\n", full / 48.0, gone / 48.0);
      check("gate: it holds 50 ms from when it has heard the end, and is 60 dB down 100 ms later", near((float)full / 48, 50 + 39, 3) && near((float)(gone - full) / 48, 100, 5)); }
    { again(); tone(RATE, 1000, 0.0023f); run(RATE); int never = !get("open"); tone(RATE, 1000, 0.1f); run(RATE); tone(RATE, 1000, 0.0023f); run(RATE); int still = get("open") == 1;
      tone(RATE, 1000, 0.0018f); run(RATE); check("gate: 3 dB under the threshold keeps it open but does not open it, 5 dB closes it", never && still && !get("open")); }
    again(); set("floor", -20); tone(RATE, 220, 0.002f); run(RATE); check("gate: it can only turn down", near(top(RATE / 2, RATE), 0.0002f, 2e-6f));
    set("bypass", 1); run(4800); noise(RATE, 0.001f); memcpy(was, b, sizeof was); run(RATE); check("gate: bypassed", !memcmp(was, b, RATE * 8) && get("open") == 1);
    rough("gate", 1); fx->destroy(S);

    /* ---- Compressor */
    load(argv[1], "comp");
    tone(RATE, 220, 0.07f); memcpy(was, b, sizeof was); run(RATE);
    check("compressor: under the threshold it changes nothing, bit for bit", !memcmp(was, b, RATE * 8) && get("reduction") == 0);
    { float worst = 0, worst2 = 0; static const float ratio[] = { 2, 4, 20 }, in[] = { -14, -8, 0 };
      for (int r = 0; r < 3; r++) for (int i = 0; i < 3; i++) {
          again(); set("ratio", ratio[r]); set("release", 1000); set("attack", 1);
          tone(RATE * 2, 1000, powf(10, in[i] / 20)); run(RATE * 2);
          float want = -20 + (in[i] + 20) / ratio[r], got = dB(top(RATE, RATE * 2));
          worst = fmaxf(worst, fabsf(got - want)); worst2 = fmaxf(worst2, fabsf(get("reduction") - (in[i] - want))); }
      printf("  off by %.2f dB, the meter by %.2f\n", worst, worst2);
      check("compressor: 2, 4 and 20 to 1 are that", worst < 0.15f && worst2 < 0.15f); }
    { again(); set("attack", 10); for (int i = 0; i < 2 * RATE; i++) b[i] = 1; run(RATE); int t = 0; while (dB(b[2 * t]) > -15 * 0.632f && t < RATE) t++;
      printf("  attack %.1f ms\n", t / 48.0); check("compressor: the attack takes its time", near((float)t / 48, 10, 1)); }
    { set("release", 200); for (int i = 0; i < 2 * RATE; i++) b[i] = 0.01f; run(RATE); int t = 0; while (dB(b[2 * t] / 0.01f) < -15 * 0.368f && t < RATE) t++;
      printf("  release %.1f ms\n", t / 48.0); check("compressor: and the release", near((float)t / 48, 200, 25)); }
    again(); set("makeup", 6.0206f); run(4800); tone(RATE, 220, 0.05f); run(RATE); check("compressor: make-up", near(top(100, RATE), 0.1f, 1e-4f));
    set("mix", 0); run(4800); noise(RATE, 1); memcpy(was, b, sizeof was); run(RATE); check("compressor: mix at 0 is the sound itself", !memcmp(was, b, RATE * 8));
    set("mix", 1); set("bypass", 1); run(4800); noise(RATE, 1); memcpy(was, b, sizeof was); run(RATE); check("compressor: bypassed", !memcmp(was, b, RATE * 8) && get("reduction") == 0);
    { again(); for (int i = 0; i < RATE; i++) { b[2 * i] = 1; b[2 * i + 1] = 0.1f; } run(RATE); check("compressor: left and right get the same", near(b[2 * RATE - 1] / b[2 * RATE - 2], 0.1f, 1e-5f)); }
    { again(); run(10); tone(RATE, 100, 0.5f); for (int k = 0; k < RATE; k += 4800) { set("makeup", k / 4800 % 2 ? 0 : 12); fx->process(S, b + 2 * k, 4800); }
      float step = 0; for (int k = 1; k < RATE; k++) step = fmaxf(step, fabsf(b[2 * k] - b[2 * k - 2])); check("compressor: turned quickly, no clicks", step < 0.05f); }
    rough("compressor", 17); fx->destroy(S);

    /* ---- Delay */
    load(argv[1], "delay");
    set("tone", 16000); set("time", 100); set("repeat", 0.5f); set("echo", 1); run(RATE);
    again(); set("tone", 16000); set("time", 100); set("repeat", 0.5f); set("echo", 1); memset(b, 0, sizeof b); run(4800);
    memset(b, 0, sizeof b); tone(960, 500, 0.5f); run(RATE);
    { float e1 = top(4800, 5760), e2 = top(9600, 10560), e3 = top(14400, 15360);
      printf("  echoes %.3f %.3f %.3f of 0.5\n", e1, e2, e3);
      check("delay: echoes at 100, 200 and 300 ms, each half the last", near(top(0, 960), 0.5f, 1e-3f) && e1 > 0.47f && e1 <= 0.51f && near(e2 / e1, 0.5f, 0.02f) && near(e3 / e2, 0.5f, 0.02f)); }
    check("delay: and nothing between", top(1100, 4790) == 0 && top(6000, 9590) < 0.002f);
    { uint32_t t = 0; while (fx->tail(S) && t < RATE * 8) { memset(b, 0, 512 * sizeof *b); fx->process(S, b, 256); t += 256; }
      printf("  silent after %.2f s\n", 1 + t / 48000.0); memset(b, 0, sizeof b); run(RATE); check("delay: its tail ends when the echoes do", t > 0 && t < RATE * 2 && top(0, RATE) < 0.5e-4f); }
    again(); run(100); set("echo", 0); run(RATE); noise(RATE, 1); memcpy(was, b, sizeof was); run(RATE); check("delay: no echo, the sound itself", !memcmp(was, b, RATE * 8));
    again(); set("way", 1); set("time", 100); set("echo", 1); memset(b, 0, sizeof b); run(4800); memset(b, 0, sizeof b); tone(960, 500, 0.5f); run(RATE);
    { float l1 = 0, r1 = 0, l2 = 0, r2 = 0; for (int i = 4800; i < 5760; i++) { l1 = fmaxf(l1, fabsf(b[2 * i])); r1 = fmaxf(r1, fabsf(b[2 * i + 1])); } for (int i = 9600; i < 10560; i++) { l2 = fmaxf(l2, fabsf(b[2 * i])); r2 = fmaxf(r2, fabsf(b[2 * i + 1])); }
      check("delay: from side to side", l1 > 0.4f && r1 < 0.01f && r2 > 0.35f && l2 < 0.01f); }
    { again(); set("echo", 1); set("repeat", 0); tone(RATE * 2, 100, 0.3f); for (int k = 0; k < RATE * 2; k += 9600) { set("time", 50 + 37 * (float)(k / 9600)); fx->process(S, b + 2 * k, 9600); }
      float step = 0; for (int k = 1; k < RATE * 2; k++) step = fmaxf(step, fabsf(b[2 * k] - b[2 * k - 2])); printf("  steepest %.4f\n", step); check("delay: another time, no clicks", step < 0.3f * 2 * 0.0131f * 1.5f); }
    set("bypass", 1); run(4800); noise(RATE, 1); memcpy(was, b, sizeof was); run(RATE); int quiet = !memcmp(was, b, RATE * 8) && fx->tail(S) == 0;
    set("bypass", 0); memset(b, 0, sizeof b); run(RATE); check("delay: bypassed; and no old echoes after it", quiet && top(0, RATE) == 0);
    rough("delay", 25); fx->destroy(S);

    /* ---- Limiter */
    load(argv[1], "limit");
    const uint32_t late = fx->latency(S);
    noise(RATE, 0.9f); memcpy(was, b, sizeof was); run(RATE);
    check("limiter: under the ceiling it is only 1.5 ms late, bit for bit", late == 72 && !memcmp(was, b + 2 * late, (RATE - late) * 8) && top(0, late) == 0);
    { uint32_t t = fx->tail(S); memset(b, 0, sizeof b); run(t); check("limiter: its tail is what it still holds", t == late && !memcmp(b, was + 2 * (RATE - late), late * 8) && fx->tail(S) == 0); }
    { again(); srand(3); int ok = 1; volatile float down = -1; float ceiling = powf(10, down / 20), most = 0; set("ceiling", -1); set("release", 10);
      for (int r = 0; r < 40; r++) { for (int i = 0; i < 2 * RATE; i++) b[i] = rand() % 200 ? 0.3f * rnd() : 12 * rnd(); run(RATE); float t = top(0, RATE); most = fmaxf(most, t); ok &= t <= ceiling; }
      printf("  loudest %.6f of %.6f\n", most, ceiling); check("limiter: not one sample over the ceiling", ok && most > ceiling * 0.95f); }
    { again(); set("drive", 12); run(RATE); tone(RATE, 1000, 0.5f); run(RATE); float low = 1; for (int i = RATE / 2; i + 48 < RATE; i += 48) low = fminf(low, top((uint32_t)i, (uint32_t)i + 48));
      printf("  a tone 6 dB over: %.3f, turned down %.2f dB\n", low, get("reduction")); check("limiter: a loud tone stays a tone", low > 0.93f && top(RATE / 2, RATE) <= 0.9661f && near(get("reduction"), 6.3f, 0.3f)); }
    { double sum = 0, other = 0, re = 0, im = 0; for (int i = 0; i < RATE / 2; i++) { double x = b[RATE + 2 * i], p = 2 * M_PI * 1000 * i / RATE; sum += x * x; re += x * cos(p); im += x * sin(p); }
      other = sum - 2 * (re * re + im * im) / (RATE / 2); printf("  distortion %.2f %%\n", 100 * sqrt(fmax(other, 0) / sum)); check("limiter: with little distortion", other / sum < 0.01 * 0.01); }
    { again(); memset(b, 0, sizeof b); for (int i = 0; i < 2 * RATE; i++) b[i] = 0.5f; b[2 * 1000] = 4; run(RATE); float step = 0; for (int i = 200; i < RATE; i++) step = fmaxf(step, fabsf(b[2 * i + 1] - b[2 * i - 1]));
      check("limiter: one peak turns down both sides, gently", step < 0.01f && get("reduction") == 0); }
    set("bypass", 1); run(RATE); noise(RATE, 5); memcpy(was, b, sizeof was); run(RATE); check("limiter: bypassed, as late as before", !memcmp(was, b + 2 * late, (RATE - late) * 8) && fx->latency(S) == late);
    again();        /* (it still holds what was louder than 1) */
    rough("limiter", 1); fx->destroy(S);
    printf("%d failed\n", bad);
    return bad != 0;
}
