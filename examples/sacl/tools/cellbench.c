/* SPDX-License-Identifier: GPL-2.0-only
 *
 * cellbench.c - what it costs to run each effect in a process of its own:
 *
 *   cellbench PEDALS CACHE SACL_CELL [PEDAL [SECONDS]]
 *
 * For 1 to 32 of PEDAL (cleanboost, which does next to nothing) in a row,
 * and blocks of 64 to 256 frames at 48 kHz: how long the board needs for a
 * block, in microseconds, in one process and in many. It waits between
 * blocks as a sound card does, SECONDS (1) for each line. "late" is how many
 * blocks took longer than the sound in them lasts.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "board.h"

#define RATE 48000

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e6 + (double)t.tv_nsec / 1e3;
}

static int by_size(const void *a, const void *b) { return (*(const float *)a > *(const float *)b) - (*(const float *)a < *(const float *)b); }
static void say(void *user, const char *words) { (void)user; fprintf(stderr, "cellbench: %s\n", words); }
static void die(const char *what) { say(0, what); exit(1); }

static void line(struct sacl_shelf *shelf, const char *how, const char *pedal, int pedals, uint32_t block, double seconds)
{
    const struct sacl_board_to to = { .say = say };
    struct sacl_board *b = sacl_board_new(shelf, RATE, 2, &to);
    const double each = block * 1e6 / RATE;
    const int count = (int)(seconds * 1e6 / each);
    float x[256 * 2], *took = malloc((size_t)count * sizeof *took);
    const char *why;
    int late = 0;
    if (!b || !took) die("not enough memory");
    for (int i = 0; i < pedals; i++) if ((why = sacl_board_add(b, pedal, 0, (uint32_t)i))) die(why);
    double next = now(), tidied = next;
    for (int i = -100; i < count; i++) {        /* the first ones do not count */
        for (uint32_t k = 0; k < block * 2; k++) x[k] = (float)(k % 97) / 400;
        const double t = now();
        sacl_board_process(b, x, block);
        const double d = now() - t;
        if (i >= 0) { took[i] = (float)d; late += d > each; }
        if (now() - tidied > 30e3) { sacl_board_tidy(b); tidied = now(); }
        next += each;
        const double rest = next - now();
        if (rest > 0) nanosleep(&(struct timespec){ 0, (long)(rest * 1e3) }, 0); else next = now();
    }
    for (int i = 0; i < pedals; i++) {
        struct sacl_board_pedal p;
        if (!sacl_board_look(b, (uint32_t)i, &p) || p.fault) die("a pedal was muted");
    }
    qsort(took, (size_t)count, sizeof *took, by_size);
    printf("%-10s %6d %6u %8.1f %8.1f %8.1f %8.1f %6d\n", how, pedals, block, took[count / 2], took[count * 99 / 100], took[count - 1], each, late);
    fflush(stdout);
    free(took);
    sacl_board_free(b);
}

int main(int argc, char **argv)
{
    static const int pedals[] = { 1, 4, 8, 16, 32 };
    if (argc < 4) die("cellbench PEDALS CACHE SACL_CELL [PEDAL [SECONDS]]");
    const char *pedal = argc > 4 ? argv[4] : "cleanboost";
    const double seconds = argc > 5 ? atof(argv[5]) : 1;
    if (!(seconds >= 0.1 && seconds <= 600)) die("SECONDS: 0.1 to 600");
    printf("%-10s %6s %6s %8s %8s %8s %8s %6s\n", "", "pedals", "block", "median", "99 %", "worst", "there is", "late");
    for (int cells = 0; cells < 2; cells++) {
        struct sacl_shelf *shelf = sacl_shelf_new(argv[1], argv[2]);
        if (!shelf) die("not enough memory");
        if (cells) sacl_shelf_cells(shelf, argv[3]);
        for (uint32_t block = 64; block <= 256; block *= 2)
            for (size_t i = 0; i < sizeof pedals / sizeof *pedals; i++) line(shelf, cells ? "processes" : "together", pedal, pedals[i], block, seconds);
        sacl_shelf_free(shelf);
    }
    return 0;
}
