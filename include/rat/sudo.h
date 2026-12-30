#pragma once

#include <stdint.h>

/*
 * Protocol of the sudo service (registered as "sudo"): run a program as
 * root, if the caller may.
 *
 * The service runs as root. It learns who calls from the kernel (accept),
 * and then:
 *   - root: runs the program, no questions;
 *   - a user in the group "wheel" (/etc/group): asks for that user's OWN
 *     password on the display server's trusted prompt, up to 3 times, and
 *     checks it against /etc/shadow;
 *   - anyone else: refuses, without a prompt.
 * Every request asks again: a correct password is not remembered.
 *
 * The program is started as a child of the service (as root), not of the
 * caller, so the caller cannot wait() for it; it gets the pid, and can
 * watch() it.
 *
 * On a terminal (SUDO_ON_PTY) the program must share the caller's
 * pseudo-terminal, so it reads and writes the same window. The caller
 * owns that pty, but the program is the service's child, so a handshake
 * hands it over: the service spawns the program SUSPENDED with its
 * stdin/stdout set to pty handle `pty` and replies with the pid; the
 * caller grants that pty handle to the pid (pty_grant) and then asks the
 * service to SUDO_RESUME it. Only the parent (the service) may resume, so
 * the resume cannot be done by the caller directly. The program joins the
 * caller's session and process group (RAT_PROC_JOIN), so it is part of the
 * caller's job: Ctrl+C and Ctrl+Z reach both, and a shell may take the
 * terminal's foreground.
 *
 * SUDO_PASSWD changes the caller's OWN password, for anyone with an
 * account (wheel or not): args holds the new one (argc 1). The service
 * asks for the current password on the trusted prompt (3 tries, as above),
 * then writes the new hash to /etc/shadow (lib/users.h). Root is not
 * asked. The reply is SUDO_STARTED (pid 0) when it is changed; a locked
 * account has no current password and cannot change it this way.
 */

#define SUDO_ARGS_MAX 1024

#define SUDO_RUN    1               /* run args[] (see flags) */
#define SUDO_RESUME 2               /* resume a SUDO_ON_PTY child (pid) */
#define SUDO_PASSWD 3               /* change the caller's own password (args) */
#define SUDO_CHECK  4               /* is pid a SUDO_ON_PTY child waiting for
                                       client to resume it? (ptyd asks, before
                                       it lets client grant its pty to pid,
                                       which is not client's own child) */

#define SUDO_ON_PTY 1               /* flags: run on the caller's pty */
#define SUDO_IN_CWD 2               /* flags: args holds one more string after
                                       the argc ones, the absolute path of the
                                       folder to run in (else /). The prompt
                                       shows it: "rm x" says nothing without */

struct sudo_request {
    uint32_t op;                    /* SUDO_RUN, SUDO_RESUME or SUDO_PASSWD */
    uint32_t argc;                  /* SUDO_RUN: strings in args */
    uint32_t flags;                 /* SUDO_RUN: SUDO_ON_PTY, SUDO_IN_CWD */
    uint32_t pty;                   /* SUDO_ON_PTY: the caller's pty slave
                                       handle, for the program's stdin/out */
    uint64_t pid;                   /* SUDO_RESUME, SUDO_CHECK: the suspended child */
    uint64_t client;                /* SUDO_CHECK: the process that would resume it */
    char args[SUDO_ARGS_MAX];       /* argc 0-terminated strings, in a row;
                                       args[0] is the program's absolute path */
};

enum sudo_result {
    SUDO_STARTED = 0,               /* pid holds the program's pid */
    SUDO_NOT_ALLOWED,               /* not root, not in wheel (or unknown) */
    SUDO_WRONG_PASSWORD,            /* 3 wrong passwords */
    SUDO_CANCELLED,                 /* Escape on the prompt */
    SUDO_NO_PROGRAM,                /* missing, not runnable, or no x bit */
    SUDO_NO_PROMPT,                 /* the display server could not ask */
    SUDO_BAD_REQUEST,
};

struct sudo_reply {
    int32_t result;                 /* enum sudo_result */
    int32_t error;                  /* a RAT_E* code with more detail, or 0 */
    uint64_t pid;
};
