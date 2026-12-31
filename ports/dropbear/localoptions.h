/* localoptions.h - Dropbear's options for LeptOS (README.md). build.sh
 * copies it into the build folder, where Dropbear looks for it; anything
 * not here keeps src/default_options.h's value. */

/* leptos.patch: a connection's session in a child of the server, over
 * pipes the server relays (a forked child gets no sockets on LeptOS), and
 * ptys without names. */
#define DROPBEAR_LEPTOS 1

/* Host keys: made on the first connection (the service runs dropbear -R),
 * in /etc/dropbear, which dropbear makes. */

/* No unix-domain sockets on LeptOS: no agent forwarding (either side), no
 * streamlocal forwarding. No X. */
#define DROPBEAR_SVR_AGENTFWD 0
#define DROPBEAR_CLI_AGENTFWD 0
#define DROPBEAR_X11FWD 0

/* No fexecve: a connection's session is a fork of the server (relayed over
 * pipes, leptos-relay.c), not a fresh exec of it. */
#define DROPBEAR_REEXEC 0

/* No crypt() or getspnam(), and /etc/shadow's hashes are LeptOS's own:
 * keys only (~/.ssh/authorized_keys). configure turns it off already. */
#define DROPBEAR_SVR_PASSWORD_AUTH 0

/* No sftp-server on LeptOS: scp with -O (the scp protocol) works. */
#define DROPBEAR_SFTPSERVER 0

/* Where the pack is: scp runs dbclient, and a login's PATH has scp. */
#define DROPBEAR_PATH_SSH_PROGRAM "/apps/dropbear/bin/dbclient"
#define DEFAULT_PATH "/bin:/usr/local/bin:/apps/dropbear/bin"
#define DEFAULT_ROOT_PATH "/bin:/usr/local/bin:/apps/dropbear/bin"

/* No /etc/motd on LeptOS. */
#define DO_MOTD 0
