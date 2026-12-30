#pragma once

/*
 * ioctl, LeptOS version: only the requests programs commonly ask of
 * terminals and pipes. The numbers are Linux's (programs never depend on
 * them, but it keeps them familiar). Anything else fails with ENOTTY.
 */
#include <sys/termios.h>        /* struct winsize */

#define TIOCGWINSZ 0x5413       /* struct winsize *: the terminal's size */
#define TIOCSWINSZ 0x5414       /* const struct winsize *: set it */
#define FIONREAD   0x541B       /* int *: bytes readable without waiting */
#define FIONBIO    0x5421       /* const int *: non-blocking on (1) or off (0) */
#define TIOCSCTTY  0x540E       /* a session leader takes the terminal */
#define TIOCGPGRP  0x540F       /* pid_t *: the foreground process group */
#define TIOCSPGRP  0x5410       /* const pid_t *: tcsetpgrp */
#define TIOCNOTTY  0x5422       /* the session gives the terminal up */
#define TIOCGSID   0x5429       /* pid_t *: the terminal's session */

#ifdef __cplusplus
extern "C" {
#endif

int ioctl(int fd, unsigned long request, ...);

#ifdef __cplusplus
}
#endif
