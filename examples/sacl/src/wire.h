/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * wire.h - a program of ours in a process of its own that answers calls:
 * LeptOS's call and reply; a socket on Linux, for the tests.
 */
#ifndef SACL_WIRE_H
#define SACL_WIRE_H

#include <stdint.h>

#define WIRE_MOST (16 * 1024)   /* bytes of a call, or an answer */

struct wire { int pid, fd, child; };

/* argv ends with 0. 0: started; -1: not. */
int wire_open(struct wire *, const char *program, char *const *argv);
/* Waits for the answer: its length, or -1 if the other is gone. */
int wire_call(struct wire *, const void *call, uint32_t size, void *answer, uint32_t room);
/* From another thread too: a call that waits ends with -1. */
void wire_kill(struct wire *);
/* Kills it, and waits until it is gone (on LeptOS, one of many may take a
   moment longer). */
void wire_close(struct wire *);

/* In the program: answer gives the length of its answer. Ends when the one
   who started the program does. */
void wire_serve(uint32_t (*answer)(const void *call, uint32_t size, void *answer));

#endif
