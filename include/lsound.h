#pragma once

/*
 * libsound (<lsound.h>, /lib/libsound.so): a sound card, an effect or a
 * recorder in software (docs/sound.md, "The audio graph").
 *
 * All sound of LeptOS goes through a graph: nodes with inputs and outputs,
 * and links between them. "Programs" is what all programs play, and the
 * card's node is what is heard. With libsound a program adds nodes of its
 * own, and links them:
 *
 *   static void quieter(const struct lsound_block *b, void *ud)
 *   {
 *       for (unsigned c = 0; c < 2; c++)
 *           for (uint32_t i = 0; i < b->frames; i++)
 *               b->out[c][i] = b->in[c][i] / 2;
 *   }
 *   ...
 *   lsound *l = lsound_open("Quieter", 2, 2, 0, quieter, NULL);
 *   if (!l) { perror("lsound_open"); return 1; }
 *
 * The function runs for every block, in a thread of the library's, so it
 * must be quick (a block is 256 frames, 5 ms at 48 kHz) and must not wait:
 * no files, no printing, no mutex another thread holds for long. A block
 * not done in time is silent. What it shares with the rest of the program
 * needs atomics or such a short mutex.
 *
 * Each node adds one block of delay. New nodes have no links: until there is
 * a card or another node to run for, blocks come all the same, silent.
 *
 * Users in the group audio may use this (sudo usermod -s NAME); others get
 * EPERM. Functions that return int return 0, or -1 with errno set.
 */

#include <stdint.h>
#include <rat/audio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct lsound lsound;

struct lsound_block {
    uint32_t frames;                    /* at most AUDIO_BLOCK */
    uint32_t rate;                      /* the card's; it can change with the card */
    uint64_t frame;                     /* the first frame's number; no gaps unless
                                           a block came too late to be done */
    int64_t  time;                      /* about when it is heard: CLOCK_MONOTONIC, ns */
    struct audio_transport transport;   /* playing, tempo, position at the first frame */
    const float *const *in;             /* in[port][frame], -1.0 to 1.0 */
    float *const *out;                  /* out[port][frame]: all of them, always */
};

typedef void (*lsound_process)(const struct lsound_block *b, void *ud);

/* A node with up to 32 inputs and 32 outputs. The name, 15 characters at
   most, is shown by soundctl; it may not begin with a digit or have a ':'.
   delay: frames the program itself holds the sound back (0 for most). NULL
   with errno: EPERM, not in the group audio; ENOENT, no sound service;
   ENOSPC, too many nodes (4 in a program, 16 in all); EINVAL. */
lsound *lsound_open(const char *name, unsigned ins, unsigned outs, unsigned delay,
                    lsound_process process, void *ud);

/* The node goes, with its links. When this returns the function runs no more.
   (Never call it from the function itself.) What of the card
   heard only this node hears Programs again. */
void lsound_close(lsound *l);

/* The node's number, for links. */
uint32_t lsound_id(const lsound *l);

/* The node's function waits for another process in every block, such as one it
   lets an effect run in: that process (its first thread) then goes before
   others as the function does, until the node goes or the process ends. Without
   it a busy computer makes the block late. (Ask it by sys_call or shared
   memory: a pipe's service is not urgent.) ESRCH, there is no such process;
   EPERM, it is another user's; ENOSPC, a node can have 32; EINVAL, the
   sound service is too old for this. */
int lsound_helper(lsound *l, int pid);

/* 1: the sound service has ended (a new one starts by itself), and the node
   with it. Close it, open another. */
int lsound_lost(const lsound *l);

/* The graph now: all nodes and links. (3 KB: keep it static.) */
int lsound_graph(struct audio_graph *g);

/* In it: the number of the node with this name, of the card (its name is its
   driver's), or 0. "Programs" is the node of all that is played. */
uint32_t lsound_find(const struct audio_graph *g, const char *name);
uint32_t lsound_card(const struct audio_graph *g);

/* Link output `out` of a node to input `in` of another, or take the link
   away. One output may go to many inputs; what comes to one input is added
   up. EEXIST, it is there; ELOOP, it would close a loop; EPERM, a node is
   neither yours nor the system's; ENOENT; EINVAL. */
int lsound_link(uint32_t from, unsigned out, uint32_t to, unsigned in);
int lsound_unlink(uint32_t from, unsigned out, uint32_t to, unsigned in);

/* How long every node works on a block, and what was late when
   (rat/audio.h, struct audio_top; soundctl top shows it). Keep it static. */
int lsound_top(struct audio_top *t);

/* The transport all nodes share: AUDIO_T_GET, _PLAY, _STOP, _LOCATE (value: a
   frame), _TEMPO (beats a minute times 1000). `now` may be NULL. */
int lsound_transport(unsigned command, uint64_t value, struct audio_transport *now);

#ifdef __cplusplus
}
#endif
