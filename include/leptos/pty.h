#pragma once

/*
 * openpty: a new pseudo-terminal (as on Linux and the BSDs). *amaster is
 * the terminal's end: write the keys typed into it, read what programs
 * print. *aslave is the program's end: pass it as stdin, stdout and
 * stderr (posix_spawn file actions). `name` must be NULL (the ends have
 * no names in a filesystem); termp and winp may be NULL for the defaults
 * (canonical mode with echo, 80x25).
 *
 * Reading the master never waits: with nothing there it fails with
 * EAGAIN. It returns 0 (end of file) once every slave end is closed and
 * all output has been read.
 */

#include <sys/termios.h>

#ifdef __cplusplus
extern "C" {
#endif

int openpty(int *amaster, int *aslave, char *name, const struct termios *termp,
            const struct winsize *winp);

#ifdef __cplusplus
}
#endif
