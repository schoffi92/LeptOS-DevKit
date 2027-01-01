#pragma once

/*
 * termline - read the keyboard without blocking, a line at a time, while
 * other output (from the network) keeps coming. For telnet and nc.
 *
 * A program that waits for two things -- the user and a socket -- cannot
 * sit in a read() of the terminal: the socket's data would wait too. So
 * the terminal goes into raw mode with VMIN = 0, where a read returns at
 * once, even with nothing; termline then edits the line itself (echo,
 * Backspace) and hands it over when Enter is pressed. Output from the
 * other side goes through tl_output, which takes the half-typed line off
 * the screen first and puts it back after.
 *
 * When standard input is not a terminal (a file, the boot console), it is
 * simply read: tl_read returns what came, and TL_EOF at the end.
 */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TL_NOTHING   0          /* nothing typed yet */
#define TL_EOF      -1          /* end of input (Ctrl-D on an empty line) */
#define TL_ESCAPE   -2          /* Ctrl-] : the escape key */
#define TL_INTERRUPT -3         /* Ctrl-C */

/* After TL_EOF from a terminal go on calling tl_read: only the last two
   come then, and what else is typed is dropped. */

int  tl_start(void);            /* 1 if standard input is a terminal */

#ifdef __cplusplus
}
#endif
void tl_stop(void);             /* the terminal as it was */
int  tl_read(char *buf, size_t cap);    /* bytes (a line with '\n'), or TL_* */
int  tl_output(const void *data, size_t len);   /* show it, around the line being typed;
                                                   -1: it could not be written */
