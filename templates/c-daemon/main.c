/*
 * myapp - a LeptOS daemon: the service manager starts, stops, pauses and
 * resumes it, and libdaemon calls these functions for it (devkit
 * docs/daemons.md). What it prints goes to its log:
 * /var/log/services/myapp.log, or `service log myapp`.
 */

#include <stdio.h>

#include <ldaemon.h>

struct state {
    int beats;
};

/* every 30 s: the daemon's work goes here */
static void beat(void *ud)
{
    struct state *s = ud;
    s->beats++;
    ldaemon_log("beat %d", s->beats);
}

static int on_start(void *ud)
{
    ldaemon_log("started as service '%s'", ldaemon_name());
    ldaemon_every(30000, beat, ud);
    return 0;                           /* non-zero: it could not start */
}

static void on_pause(void *ud)
{
    (void)ud;
    ldaemon_log("pausing");             /* then frozen until resumed */
}

static void on_resume(void *ud)
{
    (void)ud;
    ldaemon_log("resumed");
}

static void on_stop(void *ud)
{
    struct state *s = ud;
    ldaemon_log("stopping after %d beat(s)", s->beats);
}

int main(void)
{
    struct state s = { 0 };
    struct ldaemon_events ev = {
        .on_start = on_start, .on_stop = on_stop, .on_pause = on_pause, .on_resume = on_resume,
    };
    return ldaemon_run(&ev, &s);
}
