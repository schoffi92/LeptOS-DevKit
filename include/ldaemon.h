#pragma once

/*
 * libdaemon (<ldaemon.h>, /lib/libdaemon.so): a daemon's main loop, for
 * the service manager's events (docs/daemons.md).
 *
 * svcd starts a daemon, and later stops (SIGTERM), pauses (SIGTSTP) and
 * resumes (SIGCONT) it. ldaemon_run turns those signals into calls of
 * the daemon's functions, always from the loop, never from a signal
 * handler, so they may do anything:
 *
 *   on_start   once, first; a non-zero return ends the daemon with it
 *   on_stop    SIGTERM (or SIGINT): clean up; then ldaemon_run returns
 *   on_pause   SIGTSTP: then the process stops (no CPU, no timers) ...
 *   on_resume  ... until SIGCONT, after which this runs
 *
 * Between events the loop runs the timers (ldaemon_every) and watches
 * descriptors (ldaemon_watch: sockets, pipes, terminals), with poll.
 *
 *   static void beat(void *ud) { ldaemon_log("still here"); }
 *   static int start(void *ud) { ldaemon_every(60000, beat, ud); return 0; }
 *   int main(void)
 *   {
 *       struct ldaemon_events ev = { .on_start = start };
 *       return ldaemon_run(&ev, NULL);
 *   }
 *
 * ldaemon_run blocks SIGTERM, SIGINT, SIGTSTP and SIGCONT (it takes them
 * with sigtimedwait). A program the daemon starts gets that blocked set:
 * give it POSIX_SPAWN_SETSIGMASK with an empty set.
 *
 * The daemon's stdout and stderr are its log (/var/log/services/<name>.log).
 * Run by hand (not from svcd), it works the same: Ctrl+C stops it,
 * Ctrl+Z pauses it, fg resumes it.
 */

#ifdef __cplusplus
extern "C" {
#endif

struct ldaemon_events {
    int (*on_start)(void *ud);
    void (*on_stop)(void *ud);
    void (*on_pause)(void *ud);
    void (*on_resume)(void *ud);
};

/* The loop: events, timers and watched descriptors until a stop (or
   ldaemon_quit). Returns the exit status: on_start's if it failed, else
   ldaemon_quit's (0 after a stop). */
int ldaemon_run(const struct ldaemon_events *ev, void *ud);

/* fn(ud) every ms milliseconds (at least 1), first after ms. A timer's id
   (> 0), or -1 if there are too many (32). */
int ldaemon_every(unsigned ms, void (*fn)(void *ud), void *ud);
/* fn(ud) once, after ms. */
int ldaemon_after(unsigned ms, void (*fn)(void *ud), void *ud);
void ldaemon_cancel(int id);

/* fn(fd, revents, ud) when fd is ready for `events` (POLLIN, POLLOUT).
   0, or -1 (too many: 16). ldaemon_unwatch stops it. */
int ldaemon_watch(int fd, short events, void (*fn)(int fd, short revents, void *ud), void *ud);
void ldaemon_unwatch(int fd);

/* End the loop after the current call, with this status (on_stop is not
   called: it is the daemon's own choice). */
void ldaemon_quit(int status);

/* A line in the log: "2026-12-22 18:01:02 <text>\n" (UTC), printf-style. */
void ldaemon_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* The service's name (LEPT_SERVICE), or "" when run by hand. */
const char *ldaemon_name(void);

#ifdef __cplusplus
}
#endif
