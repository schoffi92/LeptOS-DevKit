/* session.h: a command or shell in the guest, on this program's own
   standard input and output. */
#ifndef SESSION_H
#define SESSION_H

/* Over the connection to the host (host_reach). words[0] NULL: the shell.
   Its exit status; -1: Linux ended first. */
int session_run(int fd, char **words);
/* The end of Linux, for all windows. */
void session_stop_linux(int fd);

#endif
