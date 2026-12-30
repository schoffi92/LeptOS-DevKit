/* SPDX-License-Identifier: GPL-2.0-only
 * test_protect.c - src/protect.c. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "protect.h"

#define RATE 48000
static float x[RATE * 2], was[RATE * 2];
static struct sacl_protect *p;
static struct sacl_output o;
static int bad;

static void check(const char *what, int ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); bad += !ok; }
static float rnd(void) { return (float)rand() / (float)RAND_MAX * 2 - 1; }
static void fresh(void) { sacl_protect_free(p); p = sacl_protect_new(RATE, 2); o = (struct sacl_output)SACL_OUTPUT_FIRST; }
static void put(void) { sacl_protect_set(p, &o); }
static void run(int n) { for (int at = 0; at < n;) { int k = 1 + rand() % 500; if (k > n - at) k = n - at; sacl_protect_process(p, x + 2 * at, (uint32_t)k); at += k; } }
static void tone(double hz, float loud) { for (int i = 0; i < RATE; i++) x[2 * i] = x[2 * i + 1] = loud * (float)sin(2 * M_PI * hz * i / RATE); }
static float top(int from) { float t = 0; for (int i = 2 * from; i < 2 * RATE; i++) t = fmaxf(t, fabsf(x[i])); return t; }
static float power(int from) { double s = 0; for (int i = 2 * from; i < 2 * RATE; i++) s += (double)x[i] * x[i]; return (float)(10 * log10(s / (2 * RATE - 2 * from))); }
static float step(void) { float s = 0; for (int i = 2; i < 2 * RATE; i++) s = fmaxf(s, fabsf(x[i] - x[i - 2])); return s; }

int main(void)
{
    srand(1);
    fresh(); const uint32_t late = sacl_protect_latency(p);
    o.protect = 0; put(); memset(x, 0, sizeof x); run(RATE);
    for (int i = 0; i < 2 * RATE; i++) x[i] = 3 * rnd();
    memcpy(was, x, sizeof x); run(RATE);
    check("off: bit for bit, 1.5 ms late", late == 72 && !memcmp(x + 2 * late, was, (RATE - late) * 8) && sacl_protect_held(p) == 0);

    fresh(); o.low_cut = 0; put(); memset(x, 0, sizeof x); run(RATE); tone(440, 0.5f); memcpy(was, x, sizeof x); run(RATE);
    check("on, but the sound is not loud: the same", !memcmp(x + 2 * late, was, (RATE - late) * 8) && sacl_protect_held(p) == 0);

    { int ok = 1; float most = 0;
      for (int r = 0; r < 60; r++) {
          fresh(); o.highest = (float)-(rand() % 24); o.average = (float)-(rand() % 30); o.low_cut = (float)(rand() % 200); put();
          memset(x, 0, sizeof x); run(RATE / 4);
          const float ceiling = powf(10, o.highest / 20), loud = r % 3 ? 20 : 1;
          for (int i = 0; i < 2 * RATE; i++) x[i] = rand() % 300 ? 0.2f * rnd() : loud * rnd();
          run(RATE); const float t = top(0); ok &= t <= ceiling; most = fmaxf(most, t / ceiling); }
      printf("  loudest %.6f of the highest level\n", most); check("no sample over the highest level", ok && most > 0.95f); }

    fresh(); o.average = 0; put(); tone(1000, 2); run(RATE); tone(1000, 2); run(RATE);
    { double re = 0, im = 0, all = 0; for (int i = 0; i < RATE; i++) { double a = 2 * M_PI * 1000 * i / RATE; re += x[2 * i] * cos(a); im += x[2 * i] * sin(a); all += (double)x[2 * i] * x[2 * i]; }
      const double other = sqrt(fmax(0, all - 2 * (re * re + im * im) / RATE) / all), held = sacl_protect_held(p);
      printf("  a tone 7 dB over: distortion %.2f %%, held down %.1f dB\n", 100 * other, held); check("a loud tone stays a tone", other < 0.01 && fabs(held - 7) < 0.3); }

    fresh(); for (int r = 0; r < 4; r++) { for (int i = 0; i < 2 * RATE; i++) x[i] = 0.5f; run(RATE); }
    printf("  a constant 0.5: %.7f is left\n", top(0)); check("a constant offset is taken away", top(0) < 1e-6f);
    { float at[3]; int k = 0; for (double hz = 40; hz <= 160; hz *= 2) { fresh(); o.low_cut = 80; o.average = 0; put(); tone(hz, 0.5f); run(RATE); tone(hz, 0.5f); run(RATE); at[k++] = 20 * log10f(top(RATE / 2) / 0.5f); }
      printf("  low cut at 80 Hz: %.1f dB at 40, %.1f at 80, %.1f at 160\n", at[0], at[1], at[2]); check("the low cut, 12 dB an octave", fabsf(at[0] + 12.3f) < 0.3f && fabsf(at[1] + 3) < 0.1f && at[2] > -0.4f); }

    fresh(); o.average = -12; put(); { float early = 0, end = 0; for (int r = 0; r < 8; r++) { tone(500, 0.8f); run(RATE); if (!r) early = top(0); end = power(0); }
      printf("  a loud tone: %.2f at first, then %.1f dB on average\n", early, end); check("what stays loud is turned down, a short peak is not", early > 0.75f && fabsf(end + 12) < 1.1f && end <= -11.0f); }
    { for (int r = 0; r < 6; r++) { tone(500, 0.1f); run(RATE); } check("and is as before once it is quiet", fabsf(top(RATE / 2) - 0.1f) < 0.001f); }

    fresh(); for (int i = 0; i < 2 * RATE; i++) x[i] = i / 2 % 48 < 24 ? 16 : -16;
    run(RATE); { const float end = power(RATE / 2); run(RATE); tone(500, 0.3f); run(RATE); tone(500, 0.3f); run(RATE); printf("  far too loud: %.1f dB on average\n", end);
      check("far too loud: held, and forgotten in a second or two", fabsf(top(RATE / 2) - 0.3f) < 0.002f); }

    fresh(); tone(100, 0.5f); run(RATE); o.volume = -20; put(); tone(100, 0.5f); run(RATE);
    check("the volume glides", fabsf(top(RATE / 2) - 0.05f) < 0.001f && step() < 0.5f * 2 * (float)M_PI * 100 / RATE + 0.001f);
    o.volume = -60; put(); run(RATE); memset(x, 0, sizeof x); for (int i = 0; i < 2 * RATE; i++) x[i] = rnd(); run(RATE); check("all the way down is silence", top(RATE / 2) < 1e-6f);
    { float s = 0; fresh(); o.low_cut = 200; put(); for (int r = 0; r < 12; r++) { tone(100, 0.8f); o.protect = r % 2; put(); run(RATE); s = fmaxf(s, step()); }
      printf("  steepest %.4f, the tone itself %.4f\n", s, 0.8 * 2 * M_PI * 100 / RATE); check("switched on and off without a click", s < 0.02f); }

    fresh(); { int ok = 1; const float odd[] = { NAN, INFINITY, -INFINITY, 1e30f, -1e30f };
      for (int r = 0; r < 10; r++) { for (int i = 0; i < 2 * RATE; i++) x[i] = rand() % 50 ? rnd() : odd[rand() % 5]; o = (struct sacl_output){ r % 4 ? -10.0f * rnd() : NAN, rand() % 2, 40 * rnd(), r % 3 ? 40 * rnd() : NAN, 500 * rnd() }; put(); run(RATE);
          for (int i = 0; i < 2 * RATE; i++) ok &= x[i] >= -1001 && x[i] <= 1001; }
      o = (struct sacl_output)SACL_OUTPUT_FIRST; put(); for (int r = 0; r < 20; r++) { tone(440, 0.3f); run(RATE); }
      check("bad numbers, as sound and as settings, do no harm", ok && fabsf(top(RATE / 2) - 0.3f) < 0.001f); }

    { int ok = 1; static const uint32_t rates[] = { 8000, 44100, 96000, 192000 };
      for (int i = 0; i < 8; i++) { struct sacl_protect *q = sacl_protect_new(rates[i / 2], 1 + (uint32_t)i % 2); ok &= q != 0; if (!q) continue;
          for (int k = 0; k < 2 * RATE; k++) x[k] = 5 * rnd(); sacl_protect_process(q, x, RATE); for (int k = 0; k < RATE * (1 + i % 2); k++) ok &= fabsf(x[k]) <= powf(10, -1.0f / 20) * 1.000001f; sacl_protect_free(q); }
      check("8 to 192 kHz, mono and stereo; no other", ok && !sacl_protect_new(RATE, 3) && !sacl_protect_new(0, 2)); }
    sacl_protect_free(p);
    printf("%d failed\n", bad);
    return bad != 0;
}
