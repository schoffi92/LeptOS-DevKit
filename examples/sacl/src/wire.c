/* SPDX-License-Identifier: LGPL-2.1-only
 * wire.c - see wire.h. */
#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include "wire.h"

extern char **environ;
static char call_[WIRE_MOST], answer_[WIRE_MOST];       /* of the program's */

#ifdef __LeptOS__
#include <rat/abi.h>

static int64_t kernel(uint64_t n, uint64_t a, uint64_t b)
{
    int64_t r;
    __asm__ volatile("int $0x80" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(0), "c"(0) : "memory", "r8", "r9", "r10", "r11");
    return r;
}

int wire_open(struct wire *w, const char *program, char *const *argv)
{
    pid_t pid;
    w->fd = -1;
    w->pid = 0;
    if (posix_spawn(&pid, program, 0, 0, argv, environ)) return -1;
    w->pid = (int)pid;
    return 0;
}

int wire_call(struct wire *w, const void *call, uint32_t size, void *answer, uint32_t room)
{
    struct rat_call c = { (uint64_t)call, size, (uint64_t)answer, room };
    int64_t n = kernel(SYS_CALL, (uint64_t)w->pid, (uint64_t)&c);
    return n < 0 || n > room ? -1 : (int)n;
}

void wire_serve(uint32_t (*answer)(const void *, uint32_t, void *))
{
    const int64_t parent = getppid();
    /* (gone already, before we could watch it: nobody will call) */
    if (parent <= 1 || kernel(SYS_WATCH, (uint64_t)parent, 0) < 0) return;
    for (;;) {
        struct rat_accept a = { .buffer = (uint64_t)call_, .buffer_len = sizeof call_, .flags = RAT_ACCEPT_MESSAGES | RAT_ACCEPT_TID };
        const int64_t who = kernel(SYS_ACCEPT, (uint64_t)&a, 0);
        if (who == RAT_EMSG) {
            struct rat_message m;
            if (kernel(SYS_RECEIVE, (uint64_t)&m, RAT_RECEIVE_POLL) == RAT_KERNEL_PID && m.type == RAT_MSG_EXITED) return;
            continue;
        }
        if (who == RAT_EINTR) continue;
        if (who < 0) return;
        /* Only the one who started us is answered. */
        const uint32_t n = who == parent && a.request_len <= sizeof call_ ? answer(call_, (uint32_t)a.request_len, answer_) : 0;
        struct rat_reply r = { (uint64_t)answer_, n };
        kernel(SYS_REPLY, RAT_REPLY_TO_THREAD | a.client_tid, (uint64_t)&r);
    }
}
#else
#include <sys/socket.h>

int wire_open(struct wire *w, const char *program, char *const *argv)
{
    int s[2];
    pid_t pid;
    posix_spawn_file_actions_t f;
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, s)) return -1;
    posix_spawn_file_actions_init(&f);
    posix_spawn_file_actions_adddup2(&f, s[1], 100);
    const int bad = posix_spawn(&pid, program, &f, 0, argv, environ);
    posix_spawn_file_actions_destroy(&f);
    close(s[1]);
    if (bad) { close(s[0]); return -1; }
    w->pid = (int)pid;
    w->fd = s[0];
    return 0;
}

int wire_call(struct wire *w, const void *call, uint32_t size, void *answer, uint32_t room)
{
    ssize_t n;
    if (send(w->fd, call, size, MSG_NOSIGNAL) != (ssize_t)size) return -1;
    while ((n = recv(w->fd, answer, room, 0)) < 0 && errno == EINTR) { }
    return n > 0 ? (int)n : -1;
}

void wire_serve(uint32_t (*answer)(const void *, uint32_t, void *))
{
    for (;;) {
        ssize_t n = recv(100, call_, sizeof call_, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return;
        uint32_t k = answer(call_, (uint32_t)n, answer_);
        if (send(100, answer_, k, MSG_NOSIGNAL) != (ssize_t)k) return;
    }
}
#endif

void wire_kill(struct wire *w) { if (w->pid > 0) kill((pid_t)w->pid, SIGKILL); }

void wire_close(struct wire *w)
{
    if (w->pid <= 0) return;
    wire_kill(w);
    while (waitpid((pid_t)w->pid, 0, 0) < 0 && errno == EINTR) { }
    if (w->fd >= 0) close(w->fd);
    w->pid = 0;
}
