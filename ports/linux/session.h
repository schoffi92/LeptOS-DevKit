/* session.h: a command or shell in the guest, on this program's own
   standard input and output. */
#ifndef SESSION_H
#define SESSION_H
#include <stddef.h>

/* What to run (words[0] NULL: the shell). Before the machine runs. */
int session_prepare(char **words);
/* From the guest: for link_device. */
void session_received(const void *p, size_t n);
/* The command's status, once the machine has stopped; -1: it never came. */
int session_status(void);
/* What Linux said why it cannot start, or "". */
const char *session_trouble(void);
#endif
