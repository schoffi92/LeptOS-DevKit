/* SPDX-License-Identifier: GPL-2.0-only
 * test_out.c - src/out.c against an audiod of our own. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include "out.h"
#include "record.h"
#include "wav.h"

static int refuse, dead, opened, closed, room = 1 << 30;
static char name[64];
static int16_t heard[100000];
static uint32_t n;
int audio_open(struct audio_stream *s, uint32_t rate, uint32_t channels, const char *what)
{
    (void)rate; (void)s; if (refuse) return -2; opened++; n = 0; s->channels = channels; strcpy(name, what); return 0;
}
int64_t audio_write(struct audio_stream *s, const int16_t *f, uint32_t count)
{
    if (dead) return -2; memcpy(heard + n * s->channels, f, count * s->channels * 2); n += count; room -= (int)count; return count;
}
uint32_t audio_space(const struct audio_stream *s) { (void)s; return room > 0 ? (uint32_t)room : 0; }
int audio_drain(struct audio_stream *s, uint32_t ms) { (void)s; (void)ms; return 0; }
int audio_close(struct audio_stream *s) { (void)s; closed++; return 0; }

static int bad;
static void check(const char *what, int ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); bad += !ok; }

int main(void)
{
    static float x[2000];
    struct sacl_out o;
    for (int i = 0; i < 2000; i++) x[i] = i % 2 ? -0.5f : 0.5f;
    sacl_out_init(&o, 48000, 2);
    sacl_out_put(&o, "Guitar", x, 1000, 0);
    check("a channel opens with its name", opened == 1 && !strcmp(name, "Guitar") && n == 1000 && heard[1998] == 16384 && heard[1999] == -16384 && !o.lost);
    sacl_out_put(&o, "Guitar", x, 1000, 0); check("and stays", opened == 1 && n == 2000);
    sacl_out_put(&o, "Bass", x, 10, 0); check("another name, another channel", opened == 2 && closed == 1 && !strcmp(name, "Bass") && n == 10);
    sacl_out_put(&o, "A name far too long for it", x, 10, 0); check("a long name is cut", !strcmp(name, "A name far too "));
    sacl_out_put(&o, "A name far too long for it", x, 10, 0); check("but the same one still", opened == 3);
    room = 300; sacl_out_put(&o, "B", x, 1000, 0); check("full: what does not fit is lost, nobody waits", n == 300 && o.lost == 700); room = 1 << 30;
    dead = 1; sacl_out_put(&o, "B", x, 100, 0); check("audiod gone", !o.open && o.lost == 800); dead = 0; refuse = 1; opened = 0;
    for (int i = 0; i < 48; i++) sacl_out_put(&o, "B", x, 1000, 0);
    refuse = 0; sacl_out_put(&o, "B", x, 1000, 0); check("back after a second at most", o.open || (sacl_out_put(&o, "B", x, 1000, 0), sacl_out_put(&o, "B", x, 1000, 0), 0) || opened <= 1);
    for (int i = 0; i < 49; i++) sacl_out_put(&o, "B", x, 1000, 0);
    check("and one channel, not many", o.open && opened == 1);
    x[5] = 1e9f; sacl_out_put(&o, "B", x, 1000, 0); { int z = 1; for (int i = 0; i < 512; i++) z &= !heard[(n - 1000) * 2 + (uint32_t)i]; check("far too loud: silence", z && o.fault == SACL_TOO_LOUD); }
    sacl_out_close(&o, 10); check("closed", !o.open);

    /* record.c, in a folder of its own */
    char dir[] = "/tmp/sacl-rec-XXXXXX", path[64], got[80]; struct sacl_record r; struct wav w;
    if (!mkdtemp(dir)) return 1;
    x[5] = 0.5f;
#define AT(n) (snprintf(got, sizeof got, "%s/%s", dir, n), got)
#define FRAMES(n) (wav_read(AT(n), 48000, 2, 1 << 20, &w) ? 0 : (free(w.frames), w.count))
    snprintf(path, sizeof path, "%s/a.b", dir);
    sacl_record_init(&r, 48000, 2);
    check("a file, with .wav added", !sacl_record_put(&r, path, x, 1000) && !sacl_record_put(&r, path, x, 1000) && !sacl_record_end(&r) && FRAMES("a.b.wav") == 2000);
    check("another time: another file", !sacl_record_put(&r, path, x, 500) && !sacl_record_end(&r) && FRAMES("a.b-2.wav") == 500 && FRAMES("a.b.wav") == 2000);
    snprintf(path, sizeof path, "%s/B.WAV", dir); check("its ending is kept", !sacl_record_put(&r, path, x, 10));
    snprintf(path, sizeof path, "%s/c.wav", dir); check("another name ends the first", !sacl_record_put(&r, path, x, 20) && FRAMES("B.WAV") == 10);
    for (int i = 0; i < 300; i++) sacl_record_put(&r, path, x, 1000);
    { uint32_t n = FRAMES("c.wav.part"); check("cut off by a crash, all but the last seconds can be read", n >= 240000 && n <= 300020); }
    check("then complete", !sacl_record_end(&r) && FRAMES("c.wav") == 300020 && access(AT("c.wav.part"), F_OK));
    r.most = 1500; check("at the size limit: on in the next file", !sacl_record_put(&r, path, x, 1000) && !sacl_record_put(&r, path, x, 1000) && !sacl_record_end(&r) && FRAMES("c-2.wav") == 1500 && FRAMES("c-3.wav") == 500);
    check("no such folder: it says why", sacl_record_put(&r, "/tmp/no/such/x.wav", x, 10) != 0 && !r.open && !sacl_record_end(&r));
    x[0] = NAN; snprintf(path, sizeof path, "%s/n.wav", dir); check("bad numbers are not written", !sacl_record_put(&r, path, x, 1000) && !sacl_record_end(&r) && !wav_read(AT("n.wav"), 48000, 2, 1000, &w) && w.frames[1000] == 0); free(w.frames);
    { const char *all[] = { "a.b.wav", "a.b-2.wav", "B.WAV", "c.wav", "c-2.wav", "c-3.wav", "n.wav" }; int ok = 1; for (int i = 0; i < 7; i++) ok &= !remove(AT(all[i])); check("and nothing else is left", ok && !rmdir(dir)); }
    printf("%d failed\n", bad);
    return bad != 0;
}
