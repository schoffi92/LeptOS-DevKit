#pragma once

/*
 * Terminal settings, LeptOS version. The structure and constants follow
 * POSIX. A terminal is the slave end of a pseudo-terminal (the "pty"
 * service, rat/pty.h); the boot console is not one, so tcgetattr on it
 * fails with ENOTTY.
 */

typedef unsigned int tcflag_t;
typedef unsigned char cc_t;
typedef unsigned int speed_t;

#define NCCS 32

struct termios {
    tcflag_t c_iflag;
    tcflag_t c_oflag;
    tcflag_t c_cflag;
    tcflag_t c_lflag;
    cc_t c_cc[NCCS];
};

/* The terminal's size, in characters (POSIX 2024: tcgetwinsize). */
struct winsize {
    unsigned short ws_row;
    unsigned short ws_col;
    unsigned short ws_xpixel;
    unsigned short ws_ypixel;
};

/* c_lflag */
#define ISIG    0x0001      /* Ctrl-C, Ctrl-\, Ctrl-Z: SIGINT, SIGQUIT, SIGTSTP */
#define ICANON  0x0002      /* line by line (the opposite of "raw mode") */
#define ECHO    0x0008
#define ECHOE   0x0010
#define ECHONL  0x0040
#define NOFLSH  0x0080      /* ISIG keeps what was typed */
#define TOSTOP  0x0100      /* a background job's output stops it (SIGTTOU) */
#define IEXTEN  0x8000

/* c_iflag */
#define ICRNL   0x0100
#define IXON    0x0400

/* c_oflag */
#define OPOST   0x0001
#define ONLCR   0x0004

/* For a serial line: a pseudo-terminal has none, so these are accepted
   (raw-mode code clears and sets them) and have no effect. The values are
   the usual ones (Linux's), as the ones above are. */
#define IGNBRK  0x0001      /* c_iflag: breaks, parity, 8th bit, CR/NL */
#define BRKINT  0x0002
#define IGNPAR  0x0004
#define PARMRK  0x0008
#define INPCK   0x0010
#define ISTRIP  0x0020
#define INLCR   0x0040
#define IGNCR   0x0080
#define CSIZE   0x0030      /* c_cflag: character size, parity, stop bits */
#define CS5     0x0000
#define CS6     0x0010
#define CS7     0x0020
#define CS8     0x0030
#define CSTOPB  0x0040
#define CREAD   0x0080
#define PARENB  0x0100
#define PARODD  0x0200
#define HUPCL   0x0400
#define CLOCAL  0x0800
#define IXANY   0x0800      /* c_iflag: flow control (stored, no effect) */
#define IXOFF   0x1000
#define ECHOK   0x0020      /* c_lflag: echo a newline after the kill char */

/* Line speeds, in the low bits of c_cflag (Linux's values). A pty has no
   line: the speed is stored and reported, and changes nothing. */
#define CBAUD   0x000F
#define B0      0           /* "hang up" */
#define B50     1
#define B75     2
#define B110    3
#define B134    4
#define B150    5
#define B200    6
#define B300    7
#define B600    8
#define B1200   9
#define B1800   10
#define B2400   11
#define B4800   12
#define B9600   13
#define B19200  14
#define B38400  15

/* c_cc indexes */
#define VINTR   0
#define VQUIT   1
#define VERASE  2
#define VKILL   3
#define VEOF    4
#define VTIME   5
#define VMIN    6
#define VSTART  8
#define VSTOP   9
#define VSUSP   10
#define VEOL    11

/* tcsetattr: when the change applies (all the same here: at once) */
#define TCSANOW   0
#define TCSADRAIN 1
#define TCSAFLUSH 2

/* tcflush: which queue to empty */
#define TCIFLUSH  0
#define TCOFLUSH  1
#define TCIOFLUSH 2

/* tcflow: suspend or restart output or input */
#define TCOOFF    0
#define TCOON     1
#define TCIOFF    2
#define TCION     3

#ifdef __cplusplus
extern "C" {
#endif

int tcgetattr(int fd, struct termios *t);
int tcsetattr(int fd, int when, const struct termios *t);
speed_t cfgetispeed(const struct termios *t);
speed_t cfgetospeed(const struct termios *t);
int cfsetispeed(struct termios *t, speed_t speed);
int cfsetospeed(struct termios *t, speed_t speed);
int tcdrain(int fd);
int tcflow(int fd, int action);
int tcflush(int fd, int queue);
int tcsendbreak(int fd, int duration);
int tcgetwinsize(int fd, struct winsize *w);
#include <sys/types.h>
pid_t tcgetsid(int fd);
int tcsetwinsize(int fd, const struct winsize *w);

/* Raw mode in one call: no lines, no echo, no output processing. */
void cfmakeraw(struct termios *t);

#ifdef __cplusplus
}
#endif
