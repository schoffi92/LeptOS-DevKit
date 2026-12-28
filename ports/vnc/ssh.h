/* ssh.h - a connection carried by SSH: dbclient, the Dropbear port's client,
 * run as a child. It logs in with a key and connects to the VNC server there
 * ("-B"), and what that sends and takes goes through pipes: so there is no
 * port here that others on this machine could connect to. */
#pragma once

#include <stddef.h>
#include <sys/types.h>

#define SSH_KEY "~/.ssh/id_dropbear"    /* dbclient's own default */

struct ssh {
    pid_t pid;                          /* 0: none */
    int in, out, err;                   /* its stdin, stdout, stderr: our ends */
    char first[64];                     /* read already, by ssh_wait */
    size_t nfirst, nsaid;
    int ended;                          /* its stdout has */
    char said[2048];                    /* what it has said on stderr */
};

/* What is wrong with a key file, in why, or 0. */
int ssh_key_problem(const char *key, char *why, size_t size);

/* Start it. 0, or -1 with why. port is the VNC server's, on host. */
int ssh_start(struct ssh *s, const char *user, const char *host, int ssh_port,
              const char *key, int port, char *why, size_t size);

/* What there is next, waiting at most ms. SSH_QUESTION: host's key is not
   known here, and it is in key: ssh_answer. */
enum ssh_news { SSH_NOTHING, SSH_QUESTION, SSH_CONNECTED, SSH_ENDED };
enum ssh_news ssh_wait(struct ssh *s, int ms, char *key, size_t size);
void ssh_answer(struct ssh *s, int yes);

int ssh_read(struct ssh *s, char *buf, size_t len);         /* as read() */
int ssh_write(struct ssh *s, const char *buf, size_t len);  /* all of it: 0, or -1 */

/* Why it ended, if it said so: 1, or 0. */
int ssh_why(struct ssh *s, const char *user, const char *host, const char *key, char *why, size_t size);

/* End it, if it has not, and let go of everything. */
void ssh_close(struct ssh *s);
