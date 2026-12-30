/* SPDX-License-Identifier: GPL-2.0-only
 * test_pedals.c - Clean Boost, Test Bench, Troublemaker and the guard:
 * test_pedals FOLDER_WITH_THEIR_SO_FILES */
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "guard.h"
#include "sacl_effect.h"

#define RATE 48000
static const struct sacl_effect *fx;
static void *S;
static float b[RATE * 24];
static int bad;
static void check(const char *what, int ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); bad += !ok; }
static void load(const char *dir, const char *id)
{
    char p[512]; snprintf(p, sizeof p, strcmp(dir, "-") ? "%s/%s.so" : "%.0s%s.so", dir, id);     /* (-: linked to this) */
    void *l = dlopen(p, RTLD_NOW);
    const struct sacl_effect *(*e)(void) = 0;
    if (l) *(void **)&e = dlsym(l, "sacl_effect_entry");
    if (!e) { printf("FAIL %s\n", dlerror()); exit(1); }
    fx = e(); S = fx->create(RATE, 2);
}
static uint32_t id(const char *s)
{
    for (uint32_t i = 0; i < fx->param_count; i++) if (!strcmp(fx->params[i].id, s)) return i;
    printf("FAIL no %s\n", s); exit(1);
    return 0;
}
static void set(const char *s, float v) { fx->set(S, id(s), v); }
static float get(const char *s) { return fx->get(S, id(s)); }
static void noise(uint32_t n) { for (uint32_t i = 0; i < 2 * n; i++) b[i] = (float)rand() / (float)RAND_MAX * 2 - 1; }
static void run(uint32_t n) { for (uint32_t i = 0, k; i < n; i += k) { k = 1 + (i * 7 + 13) % 509; if (k > n - i) k = n - i; fx->process(S, b + 2 * i, k); } }
static float top(uint32_t from, uint32_t to) { float m = 0; for (uint32_t i = 2 * from; i < 2 * to; i++) m = fmaxf(m, fabsf(b[i])); return m; }
static int near(float x, float y, float e) { return fabsf(x - y) <= e; }
static uint32_t crossings(uint32_t from, uint32_t to) { uint32_t n = 0; for (uint32_t i = from + 1; i < to; i++) n += b[2 * i - 2] < 0 && b[2 * i] >= 0; return n; }

int main(int argc, char **argv)
{
    static float was[RATE * 2];
    if (argc != 2) return 2;

    load(argv[1], "boost");
    noise(RATE); memcpy(was, b, sizeof was); run(RATE);
    check("boost: 0 dB changes nothing, bit for bit", !memcmp(was, b, sizeof was));
    set("gain", 20); set("gain", 0); run(1000); noise(RATE); memcpy(was, b, sizeof was); run(RATE);
    check("boost: nor after a turn and back", !memcmp(was, b, sizeof was));
    set("gain", 6.0206f); for (int i = 0; i < 2 * RATE; i++) b[i] = 0.25f; run(RATE);
    { float step = 0; for (int i = 1; i < RATE; i++) step = fmaxf(step, fabsf(b[2 * i] - b[2 * i - 2]));
      check("boost: +6 dB is double, and gets there smoothly", near(b[2 * RATE - 1], 0.5f, 1e-5f) && step < 0.001f && b[0] < 0.26f); }
    set("bypass", 1); run(1000); noise(RATE); memcpy(was, b, sizeof was); run(RATE);
    check("boost: bypassed changes nothing", !memcmp(was, b, sizeof was) && near(get("gain"), 6.0206f, 1e-4f));
    set("gain", NAN); set("gain", 1e9f);
    check("boost: values stay in range", get("gain") == 20);
    fx->destroy(S);

    load(argv[1], "bench");
    noise(RATE); memcpy(was, b, sizeof was); run(RATE);
    check("bench: through changes nothing", !memcmp(was, b, sizeof was) && fx->tail(S) == 0);
    set("reset", 1);
    for (int i = 0; i < RATE; i++) { b[2 * i] = 0.5f; b[2 * i + 1] = 0.25f; } run(RATE);
    check("bench: measures left and right", near(get("left"), -6.02f, .01f) && near(get("right"), -12.04f, .01f) && !get("clipped"));
    memset(b, 0, sizeof b); run(RATE);
    check("bench: a peak falls 20 dB a second", near(get("left"), -26.02f, .1f));
    b[1000] = 1; run(RATE); memset(b, 0, sizeof b); run(RATE);
    check("bench: clipping stays shown until reset", get("clipped") == 1 && (set("reset", 1), get("clipped") == 0) && get("left") == -96);
    set("source", 1); run(RATE); memset(b, 0, sizeof b); run(RATE);
    check("bench: a 1000 Hz tone at -12 dB", near((float)crossings(0, RATE), 1000, 1) && near(top(0, RATE), 0.2512f, 0.0005f) && fx->tail(S) == SACL_FOREVER);
    set("source", 4); run(RATE); memset(b, 0, sizeof b); run(RATE * 3);
    { int n = 0; for (int i = 0; i < 2 * RATE * 3; i += 2) n += b[i] != 0; check("bench: clicks, one a second", n == 3 && near(top(0, RATE * 3), 0.2512f, 0.0005f)); }
    set("source", 2); set("level", 0); run(RATE * 10); 
    check("bench: the sweep goes up", crossings(RATE, RATE * 2) < 100 && crossings(RATE * 8, RATE * 9) > 4000 && top(0, RATE * 10) <= 1);
    set("source", 3); run(RATE); run(RATE);
    { double sum = 0, sq = 0; for (int i = 0; i < 2 * RATE; i += 2) sum += b[i], sq += b[i] * b[i];
      check("bench: noise is even", fabs(sum / RATE) < 0.02 && fabs(sqrt(sq / RATE) - 0.5774) < 0.01 && top(0, RATE) <= 1); }
    set("source", 1); set("frequency", 1000); run(RATE); 
    { float step = 0; set("source", 0); memset(b, 0, sizeof b); run(RATE); for (int i = 1; i < RATE; i++) step = fmaxf(step, fabsf(b[2 * i] - b[2 * i - 2]));
      check("bench: the sound goes without a click", step < 0.15f && top(1000, RATE) == 0 && fx->tail(S) == 0); }
    fx->destroy(S);

    load(argv[1], "trouble");
    enum sacl_fault f = SACL_FINE;
    noise(RATE); memcpy(was, b, sizeof was); run(RATE);
    check("trouble: well at first", !memcmp(was, b, sizeof was) && sacl_guard(&f, b, RATE * 2) == SACL_FINE && !memcmp(was, b, sizeof was));
    set("invalid", 1); run(256); check("guard: mutes invalid numbers", sacl_guard(&f, b, 512) == SACL_INVALID && top(0, 256) == 0 && get("broken") == 1);
    set("behave", 1); noise(256); run(256); check("guard: and stays so until it is told", sacl_guard(&f, b, 512) == SACL_INVALID && top(0, 256) == 0);
    f = SACL_FINE; set("loud", 1); memset(b, 0, sizeof b); run(256); check("guard: mutes what is far too loud", sacl_guard(&f, b, 512) == SACL_TOO_LOUD && top(0, 256) == 0);
    f = SACL_FINE; b[0] = 15.9f; b[511] = -15.9f; check("guard: but not a hot mix", sacl_guard(&f, b, 512) == SACL_FINE && b[0] == 15.9f);
    b[511] = NAN; check("guard: one bad sample at the end is enough", sacl_guard(&f, b, 512) == SACL_INVALID && b[0] == 0);
    fx->destroy(S);

    /* ---- Tuner. A plucked string: harmonics over a weak lowest one. */
    load(argv[1], "tuner");
    { static const struct { float hz; const char *note, *octave; float cents; } n[] = {
          { 27.5f, "A", "0", 0 }, { 30.868f, "B", "0", 0 }, { 41.203f, "E", "1", 0 }, { 82.407f, "E", "2", 0 }, { 110, "A", "2", 0 },
          { 146.832f, "D", "3", 0 }, { 195.998f, "G", "3", 0 }, { 246.942f, "B", "3", 0 }, { 329.628f, "E", "4", 0 }, { 440, "A", "4", 0 },
          { 442.55f, "A", "4", 10 }, { 435, "A", "4", -19.8f }, { 277.183f, "C#", "4", 0 }, { 880, "A", "5", 0 }, { 1046.5f, "C", "6", 0 },
          { 2093, "C", "7", 0 }, { 3136, "G", "7", 0 }, { 84.09f, "E", "2", 35 } };
      for (int kind = 0; kind < 2; kind++) {
          float worst = 0; int wrong = 0;
          for (size_t i = 0; i < sizeof n / sizeof *n; i++) {
              if (kind && n[i].hz > 1500) continue;
              for (int k = 0; k < RATE; k++) {
                  double p = 2 * M_PI * n[i].hz * k / RATE;
                  double v = kind ? 0.05 * sin(p) + 0.2 * sin(2 * p + 1) + 0.15 * sin(3 * p + 2) + 0.05 * sin(5 * p) + 0.004 * ((double)rand() / RAND_MAX - 0.5) : 0.3 * sin(p);
                  b[2 * k] = b[2 * k + 1] = (float)v;
              }
              run(RATE);
              const char *note = fx->params[id("note")].choices[(int)get("note")], *octave = fx->params[id("octave")].choices[(int)get("octave")];
              float off = fabsf(get("cents") - n[i].cents);
              if (strcmp(note, n[i].note) || strcmp(octave, n[i].octave)) { wrong++; printf("  %g Hz: %s%s %g\n", n[i].hz, note, octave, get("cents")); }
              else { if (off > 0.5f) printf("  %g Hz: %.2f cents off\n", n[i].hz, off); if (off > worst) worst = off; }
              if (get("flat") + get("intune") + get("sharp") != 1 || (get("intune") == 1) != (fabsf(get("cents")) <= 3)) wrong++;
          }
          printf("  off by %.2f cents at most\n", worst);
          check(kind ? "tuner: strings, with harmonics and noise" : "tuner: pure tones over seven octaves", !wrong && worst < (kind ? 0.5f : 1.5f)); } }
    memset(b, 0, sizeof b); run(RATE); check("tuner: silence is no note", get("note") == 0 && get("frequency") == 0 && get("flat") + get("intune") + get("sharp") == 0);
    noise(RATE); memcpy(was, b, sizeof was); run(RATE); check("tuner: nor is noise, which goes through unchanged", get("note") == 0 && !memcmp(b, was, sizeof was));
    set("reference", 432); for (int k = 0; k < RATE; k++) b[2 * k] = b[2 * k + 1] = 0.3f * (float)sin(2 * M_PI * 432 * k / RATE); run(RATE);
    check("tuner: A can be 432 Hz", get("note") == 10 && fabsf(get("cents")) < 0.5f && get("intune") == 1);
    set("mute", 1); noise(RATE); run(RATE); check("tuner: muted", top(1000, RATE) == 0); set("mute", 0);
    for (int k = 0; k < RATE; k++) b[2 * k] = b[2 * k + 1] = NAN; run(RATE); for (int k = 0; k < RATE; k++) b[2 * k] = b[2 * k + 1] = 0.3f * (float)sin(2 * M_PI * 432 * k / RATE); run(RATE);
    check("tuner: well again after bad numbers", get("note") == 10);
    fx->destroy(S);
    for (uint32_t r = 8000; r <= 192000; r *= 2) { static float m[192000]; S = fx->create(r, 1); for (uint32_t k = 0; k < r; k++) m[k] = 0.3f * (float)sin(2 * M_PI * 110 * k / r);
        for (uint32_t k = 0; k + 256 <= r; k += 256) fx->process(S, m + k, 256);
        if (get("note") != 10 || fabsf(get("cents")) > 0.5f) { bad++; printf("FAIL tuner at %u Hz: %g\n", r, get("frequency")); } fx->destroy(S); }

    /* ---- Equalizer */
    load(argv[1], "eq");
    noise(RATE); memcpy(was, b, sizeof was); run(RATE); check("eq: flat changes nothing, bit for bit", !memcmp(b, was, sizeof was));
    { static const char *band[] = { "hz63", "hz125", "hz250", "hz500", "hz1k", "hz2k", "hz4k", "hz8k", "level" };
      static const float hz[] = { 63, 125, 250, 500, 1000, 2000, 4000, 8000, 700 }; float worst = 0, far = 0;
      for (int i = 0; i < 9; i++) for (float db = -15; db <= 15; db += 7.5f) {
          set(band[i], db); run(RATE / 4); 
          for (int j = 0; j < 9; j++) { if (j != i && (abs(i - j) < 3 || i == 8 || j == 8)) continue;
              double in = 0, out = 0; for (int k = 0; k < RATE; k++) b[2 * k] = b[2 * k + 1] = 0.1f * (float)sin(2 * M_PI * hz[j] * k / RATE);
              for (int k = RATE / 2; k < RATE; k++) in += b[2 * k] * b[2 * k]; run(RATE); for (int k = RATE / 2; k < RATE; k++) out += b[2 * k] * b[2 * k];
              float g = 10 * (float)log10(out / in); if (j == i) worst = fmaxf(worst, fabsf(g - db)); else far = fmaxf(far, fabsf(g)); }
          set(band[i], 0); }
      printf("  slider off by %.3f dB, three away moved by %.2f dB\n", worst, far); check("eq: each slider does what it says, where it says", worst < 0.05f && far < 1.5f); }
    run(RATE); noise(RATE); memcpy(was, b, sizeof was); run(RATE); check("eq: all back to the middle: untouched again", !memcmp(b, was, sizeof was));
    { float step = 0; for (int k = 0; k < RATE * 2; k++) b[2 * k] = b[2 * k + 1] = 0.1f * (float)sin(2 * M_PI * 500 * k / RATE);
      for (int k = 0; k < RATE * 2; k += 4800) { set("hz500", k / 4800 % 2 ? 15 : -15); fx->process(S, b + 2 * k, 4800); }
      for (int k = 1; k < RATE * 2; k++) step = fmaxf(step, fabsf(b[2 * k] - b[2 * k - 2])); check("eq: moved quickly, no clicks", step < 0.1f * 5.7f * 0.0655f * 1.3f); }
    for (int i = 0; i < 9; i++) fx->set(S, (uint32_t)i, 15); noise(RATE); run(RATE); b[0] = NAN; run(10); noise(RATE); run(RATE); check("eq: all the way up, and well again after a bad number", top(1000, RATE) < 400 && top(1000, RATE) > 1);
    set("bypass", 1); run(RATE); noise(RATE); memcpy(was, b, sizeof was); run(RATE); check("eq: bypassed", !memcmp(b, was, sizeof was));
    fx->destroy(S);

    /* ---- Octave shifter, with the tuner to hear it */
    load(argv[1], "octave"); const struct sacl_effect *oct = fx; void *os = S; load(argv[1], "tuner"); const struct sacl_effect *tun = fx; void *ts = S; fx = oct; S = os;
    noise(RATE); memcpy(was, b, sizeof was); run(RATE); check("octave: same changes nothing", !memcmp(b, was, sizeof was) && fx->tail(S) == 0);
    { static const float from[] = { 82.407f, 110, 196, 329.628f, 659.255f }; static const int by[] = { -24, -12, -7, -1, 1, 5, 12, 19, 24 }; float worst = 0, dip = 1, step = 0; int wrong = 0;
      for (int kind = 0; kind < 2; kind++) for (size_t i = 0; i < 5; i++) for (size_t j = 0; j < 9; j++) {
          float want = from[i] * powf(2, (float)by[j] / 12), base = kind ? 0 : 0.3f; if (want < 30 || want > 2500) continue;
          fx = oct; S = os; int o = by[j] / 12; set("octave", (float)o); set("notes", (float)(by[j] - 12 * o));
          for (int k = 0; k < RATE; k++) { double p = 2 * M_PI * from[i] * k / RATE; b[2 * k] = b[2 * k + 1] = (float)(base * sin(p) + (kind ? 0.15 * sin(p) + 0.1 * sin(2 * p + 1) + 0.06 * sin(3 * p) + 0.03 * sin(4 * p + 2) : 0)); }
          run(RATE);
          if (!kind) for (int k = RATE / 4; k + 2400 < RATE; k += 2400) dip = fminf(dip, top((uint32_t)k, (uint32_t)k + 2400) / 0.3f);
          if (!kind) for (int k = RATE / 4; k < RATE; k++) step = fmaxf(step, fabsf(b[2 * k] - b[2 * k - 2]) / (0.3f * 2 * (float)M_PI * want / RATE));
          fx = tun; S = ts; run(RATE); float off = 1200 * fabsf(log2f(get("frequency") / want));
          if (!(off < 15)) { wrong++; printf("  %g Hz by %d: %g, not %g\n", from[i], by[j], get("frequency"), want); } else worst = fmaxf(worst, off); }
      printf("  notes off by %.1f cents at most, quietest %.2f, steepest %.2f times the tone\n", worst, dip, step);
      check("octave: the right notes, up and down", !wrong); check("octave: steady, and no clicks at the joins", dip > 0.85f && step < 1.6f); }
    fx = oct; S = os; set("octave", 2); set("notes", 12); for (int k = 0; k < RATE; k++) b[2 * k] = b[2 * k + 1] = 0.3f * (float)sin(2 * M_PI * 9000 * k / RATE); run(RATE);
    check("octave: too high to play is left out, not turned into other notes", top(RATE / 2, RATE) < 0.02f);
    memset(b, 0, sizeof b); { uint32_t t = 0; while (fx->tail(S) && t < RATE) { memset(b, 0, 256 * 2 * sizeof *b); fx->process(S, b, 256); t += 256; } check("octave: then it falls silent", t < RATE / 2 && top(0, 256) < 0.001f); }
    set("octave", 0); set("notes", 0); run(1000); noise(RATE); memcpy(was, b, sizeof was); run(RATE); check("octave: back to same: untouched again", !memcmp(b, was, sizeof was));
    srand(2); { int ok = 1; for (int i = 0; i < 4000; i++) { fx->set(S, (uint32_t)rand() % 5, i % 91 ? (float)(rand() % 26) - 13 : NAN); uint32_t c = 1 + (uint32_t)rand() % 600; noise(c); fx->process(S, b, c); ok &= top(0, c) < 4; } check("octave: 4000 random changes", ok); }
    oct->destroy(os); tun->destroy(ts);

    /* ---- Forward */
    load(argv[1], "forward");
    static float got[RATE * 2]; uint32_t n = 0, k;
    noise(RATE); memcpy(was, b, sizeof was); run(RATE);
    check("forward: off, all goes through", !memcmp(b, was, sizeof was) && fx->send->take(S, got, 100) == 0 && get("sending") == 0);
    set("forward", 1);
    for (uint32_t i = 0; i < RATE; i += 480) { fx->process(S, b + 2 * i, 480); while ((k = fx->send->take(S, got + 2 * n, 256))) n += k; }
    check("forward: on, the same sound leaves the other way", n == RATE && !memcmp(got + 1000, was + 1000, sizeof got - 4000) && get("sending") == 1 && get("lost") == 0);
    check("forward: and the next pedals hear silence", top(500, RATE) == 0);
    set("through", 1); memcpy(b, was, sizeof was); n = 0; for (uint32_t i = 0; i < RATE; i += 480) { fx->process(S, b + 2 * i, 480); while ((k = fx->send->take(S, got, 256))) n += k; }
    check("forward: or hear it too", n == RATE && !memcmp(b + 1000, was + 1000, sizeof was - 4000));
    run(RATE); check("forward: not taken, it is lost, and says so", get("lost") == 1); n = 0; while ((k = fx->send->take(S, got, 256))) n += k;
    check("forward: but for the last 0.2 s", n == RATE / 5); set("forward", 0); check("forward: off resets it", get("lost") == 0);
    run(1000); while (fx->send->take(S, got, 256)) { } check("forward: off, nothing is sent", get("sending") == 0 && (run(1000), fx->send->take(S, got, 256) == 0));
#define NAME(in, out) (fx->text->set(S, id("name"), in), !strcmp(fx->send->name(S), out) && !strcmp(fx->text->get(S, id("name")), out))
    check("forward: it has a name from the start", !strcmp(fx->send->name(S), "SACL Forward"));
    check("forward: named", NAME("Guitar", "Guitar") && NAME("  Bass \n", "Bass") && NAME("", "SACL Forward") && NAME(" ", "SACL Forward"));
    check("forward: a long name is cut, at a whole letter", NAME("A very long channel name", "A very long cha") && NAME("G\303\251p-gitar \303\251nek", "G\303\251p-gitar \303\251ne") && NAME("12345678901234\303\251", "12345678901234") && NAME("123456789012345", "123456789012345"));
    check("forward: to a file, to the output, to both", !fx->send->file(S) && (set("to", 1), !fx->send->name(S) && !fx->send->file(S)) &&
          (set("forward", 1), !strcmp(fx->send->file(S), "Forward.wav")) && (set("to", 0), !fx->send->file(S) && fx->send->name(S)) && (set("to", 2), fx->send->file(S) && fx->send->name(S)));
    fx->text->set(S, id("file"), "/disk/My takes/one.wav"); check("forward: the file's name", !strcmp(fx->send->file(S), "/disk/My takes/one.wav") && !strcmp(fx->send->name(S), "123456789012345"));
    run(480); set("forward", 0); run(480); { int open = fx->send->file(S) != 0; while (fx->send->take(S, got, 256)) { } check("forward: off, the file is complete once all is taken", open && !fx->send->file(S)); }
    fx->destroy(S);

    /* ---- Splitter and mixer */
    static float b2[RATE * 2]; float *both[2] = { b, b2 };
#define PORTS(n) for (uint32_t i = 0, k; i < (n); i += k) { k = 1 + (i * 7 + 13) % 509; if (k > (n) - i) k = (n) - i; float *at[2] = { both[0] + 2 * i, both[1] + 2 * i }; fx->ports->process(S, at, k); }
    load(argv[1], "split"); noise(RATE); memcpy(was, b, sizeof was); PORTS(RATE);
    check("splitter: twice the same, bit for bit", !fx->process && fx->ports->ins == 1 && fx->ports->outs == 2 && !memcmp(b, was, sizeof was) && !memcmp(b2, was, sizeof was));
    set("volume1", 0.5f); set("volume2", 2); for (int i = 0; i < 2 * RATE; i++) b[i] = 0.25f; PORTS(RATE);
    check("splitter: each its volume", b[RATE] == 0.125f && b2[RATE] == 0.5f);
    set("to", 1); for (int i = 0; i < 2 * RATE; i++) b[i] = 0.25f; PORTS(RATE); check("splitter: only A", b[RATE] == 0.125f && b2[RATE] == 0);
    set("to", 2); for (int i = 0; i < 2 * RATE; i++) b[i] = 0.25f; PORTS(RATE);
    { float step = 0; for (int i = 1; i < RATE; i++) step = fmaxf(step, fmaxf(fabsf(b[2 * i] - b[2 * i - 2]), fabsf(b2[2 * i] - b2[2 * i - 2]))); check("splitter: only B, without a click", b[RATE] == 0 && b2[RATE] == 0.5f && step < 0.001f); }
    set("to", 0); set("volume1", NAN); set("volume2", 99); check("splitter: values stay in range", get("volume1") == 0.5f && get("volume2") == 2 && get("to") == 0);
    fx->destroy(S);

    load(argv[1], "mix"); check("mixer: two in, one out", !fx->process && fx->ports->ins == 2 && fx->ports->outs == 1);
#define BOTH(x, y) for (int i = 0; i < 2 * RATE; i++) { b[i] = i % 2 ? -(x) : (x); b2[i] = i % 2 ? -(y) : (y); } PORTS(RATE)
    BOTH(0.25f, 0.5f); check("mixer: the sum, left and right apart", b[RATE] == 0.75f && b[RATE + 1] == -0.75f && get("level1") == 0.25f && get("level2") == 0.5f && get("loud") == 0);
    set("volume1", 0.5f); BOTH(0.25f, 0.5f); check("mixer: the first quieter", b[RATE] == 0.625f); set("volume2", 0); BOTH(0.25f, 0.5f); check("mixer: the second silent", b[RATE] == 0.125f && get("level2") == 0);
    set("volume1", 1); set("volume2", 1); BOTH(0.25f, 0.0f); noise(RATE); memcpy(was, b, sizeof was); memset(b2, 0, sizeof b2); PORTS(RATE); check("mixer: with nothing on the second, the first bit for bit", !memcmp(b, was, sizeof was));
    BOTH(0.75f, 0.5f); check("mixer: says when it is too loud", get("loud") == 1 && b[RATE] == 1.25f); BOTH(0.1f, 0.1f); BOTH(0.1f, 0.1f); check("mixer: and stops saying so", get("loud") == 0);
    set("volume1", -3); set("volume2", NAN); check("mixer: values stay in range", get("volume1") == 0 && get("volume2") == 1);
    fx->destroy(S);
    printf("%d failed\n", bad);
    return bad != 0;
}
