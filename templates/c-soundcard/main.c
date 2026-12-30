/*
 * myapp - a sound card in software, made from the devkit's c-soundcard
 * template (devkit docs/sound.md, "The audio graph").
 *
 *   myapp                 the card "myapp", until Ctrl+C
 *   myapp --listen        ... and what is heard goes through its effect
 *   myapp --seconds N     ... for N seconds
 *
 * It takes in what all programs play and gives it out twice: raw and with
 * an effect (effect.c). Other programs, a recorder or a mixer, take what
 * they want:
 *
 *   inputs    0 left, 1 right
 *   outputs   0 left, 1 right: raw       2 left, 3 right: with the effect
 *
 * `soundctl nodes` shows it with its links. Its user must be in the group
 * audio: sudo usermod -s NAME.
 */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <lsound.h>

#include "effect.h"

#define ECHO_MS 300
#define FEEDBACK 0.4f

struct card {
    uint32_t rate;                      /* the echoes are made for this one */
    struct echo echo[2];
};

/* Every block, in a thread of the library's: quick, and no waiting. */
static void process(const struct lsound_block *b, void *ud)
{
    struct card *k = ud;
    if (b->rate != k->rate) {           /* the first block, or another real card */
        k->rate = b->rate;
        for (int c = 0; c < 2; c++)
            echo_init(&k->echo[c], b->rate / 1000 * ECHO_MS, FEEDBACK);
    }
    for (int c = 0; c < 2; c++) {
        memcpy(b->out[c], b->in[c], b->frames * sizeof(float));
        echo_run(&k->echo[c], b->in[c], b->out[2 + c], b->frames);
    }
}

static volatile sig_atomic_t stop;
static void on_signal(int sig)
{
    (void)sig;
    stop = 1;
}

/* From Programs into our inputs; to listen, our effect to the card instead
   of Programs. (When our node goes, audiod links Programs again.) */
static int connect_card(uint32_t me, int listen)
{
    static struct audio_graph g;
    if (lsound_graph(&g) < 0)
        return -1;
    uint32_t programs = lsound_find(&g, "Programs"), card = lsound_card(&g);
    for (unsigned c = 0; c < 2; c++)
        if (lsound_link(programs, c, me, c) < 0)
            return -1;
    for (unsigned c = 0; listen && c < 2; c++) {
        if (lsound_link(me, 2 + c, card, c) < 0)
            return -1;
        if (lsound_unlink(programs, c, card, c) < 0 && errno != ENOENT)
            return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    static struct card k;               /* big: not on the stack */
    int listen = 0, seconds = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--listen")) {
            listen = 1;
        } else if (!strcmp(argv[i], "--seconds") && i + 1 < argc) {
            seconds = atoi(argv[++i]);
        } else {
            fprintf(stderr, "usage: myapp [--listen] [--seconds N]\n");
            return 2;
        }
    }

    lsound *l = lsound_open("myapp", 2, 4, 0, process, &k);
    if (!l) {
        if (errno == EPERM)
            fprintf(stderr, "myapp: you are not in the group audio (sudo usermod -s NAME)\n");
        else
            perror("myapp: lsound_open");
        return 1;
    }
    if (connect_card(lsound_id(l), listen) < 0) {
        perror("myapp: links");
        lsound_close(l);
        return 1;
    }
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGHUP, on_signal);          /* its Terminal window was closed */
    printf("The sound card \"myapp\" is there%s. Ctrl+C ends it.\n",
           listen ? ", and you hear its echo" : "");
    fflush(stdout);

    time_t end = time(NULL) + seconds;
    while (!stop && !lsound_lost(l) && !(seconds && time(NULL) >= end))
        usleep(100000);
    int lost = lsound_lost(l);
    if (lost)
        fprintf(stderr, "myapp: the sound service has ended\n");
    lsound_close(l);
    return lost;
}
