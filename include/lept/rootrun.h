#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * root_run: a POSIX GUI program runs a command as root and reads what it
 * says (the settings panels: docs/settings.md, "How a panel is made").
 *
 * The command goes through /bin/sudo, which needs a terminal: root_run
 * opens a pseudo-terminal of its own, runs sudo on it with the command,
 * and collects everything written there. sudo asks for the user's password
 * on the display server's trusted prompt (users in wheel), and waits for
 * the command to end.
 *
 * argv: the command, argv[0] an absolute path, NULL at the end. `out`
 * gets its output (both streams, without the terminal's \r), cut at cap.
 *
 * Returns 0 if the command ran (whether it did what was asked is for the
 * caller to read in `out`: the tools end with a line saying so), 1 if sudo
 * refused (not in wheel, wrong password, cancelled: `out` holds its
 * message), or -1 if it could not be started at all (errno).
 */
int root_run(char *const argv[], char *out, size_t cap);

/* The same, typing `input` (a line, such as a password for passwd
   --stdin) on the command's terminal, with echo off so it never shows in
   `out`. A secret goes this way rather than in argv: sudo's prompt and
   log, and ps, show the arguments. */
int root_run_input(char *const argv[], const char *input, char *out, size_t cap);

#ifdef __cplusplus
}
#endif
