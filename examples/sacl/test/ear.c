/* SPDX-License-Identifier: GPL-2.0-only
 * ear.c - for test_window.py: a program that plays a tone (440 Hz, a tenth of
 * full scale), and listens in audiod's graph. Four times a second it writes to
 * FILE the links, by name, and how loud each output was of the nodes named
 * after it:
 *
 *   ear FILE NODE... */
#include <audio.h>
#include <errno.h>
#include <lsound.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define EARS 16
static volatile float top[EARS];

static void hear(const struct lsound_block *b, void *unused)
{
    (void)unused;
    for (int e = 0; e < EARS; e++) for (uint32_t i = 0; i < b->frames; i++) if (fabsf(b->in[e][i]) > top[e]) top[e] = fabsf(b->in[e][i]);
}

static void *play(void *unused)
{
    struct audio_stream s;
    int16_t p[512];
    if (audio_open(&s, 48000, 2, "tone")) return unused;
    for (unsigned n = 0;;) {
        for (int i = 0; i < 256; i++, n++) p[2 * i] = p[2 * i + 1] = (int16_t)(3277 * sin(n % 1200 * 2 * M_PI * 440 / 48000));
        if (audio_write(&s, p, 256) != 256) return unused;
    }
}

int main(int argc, char **argv)
{
    static struct audio_graph g;
    struct { uint32_t node, out; const char *name; } ear[EARS];
    pthread_t t;
    char part[300];
    lsound *l = lsound_open("ear", EARS, 0, 0, hear, 0);
    if (!l || argc < 3 || pthread_create(&t, 0, play, 0)) { fprintf(stderr, "ear: %s\n", strerror(errno)); return 1; }
    snprintf(part, sizeof part, "%s.part", argv[1]);
    for (;;) {
        int ears = 0;
        if (lsound_graph(&g)) return 1;
        for (int a = 2; a < argc; a++) for (uint32_t i = 0; i < g.nodes; i++) {
            const struct audio_graph_node *n = &g.node[i];
            if (strcmp(n->name, argv[a])) continue;
            for (uint32_t o = 0; o < n->outs && ears < EARS; o++, ears++) { ear[ears].node = n->id; ear[ears].out = o; ear[ears].name = n->name; lsound_link(n->id, o, lsound_id(l), (unsigned)ears); }
        }
        usleep(50000);
        for (int e = 0; e < EARS; e++) top[e] = 0;
        usleep(200000);
        FILE *f = fopen(part, "w");
        if (!f) return 1;
        for (int e = 0; e < ears; e++) fprintf(f, "heard %s:%u %.3f\n", ear[e].name, ear[e].out, (double)top[e]);
        for (uint32_t i = 0; i < g.links; i++) {
            const char *a = "?", *b = "?";
            for (uint32_t k = 0; k < g.nodes; k++) { if (g.node[k].id == g.link[i].from) a = g.node[k].name; if (g.node[k].id == g.link[i].to) b = g.node[k].name; }
            if (strcmp(b, "ear")) fprintf(f, "link %s:%u %s:%u\n", a, g.link[i].out, b, g.link[i].in);
        }
        fclose(f);
        rename(part, argv[1]);
        for (int e = 0; e < ears; e++) lsound_unlink(ear[e].node, ear[e].out, lsound_id(l), (unsigned)e);
    }
}
