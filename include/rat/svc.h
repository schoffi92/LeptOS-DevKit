#pragma once

#include <stdint.h>

/*
 * Protocol of the daemon manager, svcd (registered as "svcd";
 * docs/daemons.md).
 *
 * svcd starts the system's daemons: those /etc/daemons/<name>.conf
 * describes, each a native-daemon pack (app = <pack>) or a program
 * (exec = <path> [args]). It starts those with "start = boot" when it comes
 * up, restarts them as "restart" says, and keeps each one's output in
 * /var/log/daemons/<name>.log.
 *
 * Anyone may ask (SVC_LIST, SVC_STATUS); only root may change anything
 * (start, stop, restart, pause, resume, reload): RAT_EPERM otherwise. An
 * essential one (sudod, powerd, greeter) cannot be stopped or paused, only
 * restarted: RAT_EBUSY.
 * `daemon` is the command for all of it.
 *
 * Stopping sends SIGTERM to the daemon's process group, then SIGKILL after
 * its stop time (stop_timeout, 5 s by default). The reply to SVC_STOP comes
 * at once; SVC_STATUS shows SVC_STOPPING until it has ended.
 */

#define SVC_NAME_MAX   32
#define SVC_TEXT_MAX   96
#define SVC_MAX        48           /* daemons at most */

enum svc_op {
    SVC_LIST    = 1,    /* index -> status = index, info filled; RAT_ENOENT past the end */
    SVC_STATUS  = 2,    /* name  -> info */
    SVC_START   = 3,    /* name  -> 0 (already running: 0 too) */
    SVC_STOP    = 4,    /* name  -> 0 */
    SVC_RESTART = 5,    /* name  -> 0: stop, then start once it has ended */
    SVC_RELOAD  = 6,    /* read /etc/daemons again: new daemons are
                           added (and started if enabled for boot), gone
                           ones stopped and dropped -> how many there are */
    SVC_PAUSE   = 7,    /* name  -> 0: SIGTSTP (D2) */
    SVC_RESUME  = 8,    /* name  -> 0: SIGCONT (D2) */
};

enum svc_state {
    SVC_STOPPED  = 0,   /* not running (never started, or stopped) */
    SVC_STARTING = 1,   /* waiting to be started again (restart's pause) */
    SVC_RUNNING  = 2,
    SVC_STOPPING = 3,   /* SIGTERM sent, waiting for it to end */
    SVC_PAUSED   = 4,
    SVC_FAILED   = 5,   /* ended badly too often, or could not start */
};

struct svc_request {
    uint32_t op;                    /* enum svc_op */
    uint32_t index;                 /* SVC_LIST */
    char name[SVC_NAME_MAX];
};

struct svc_info {
    char name[SVC_NAME_MAX];
    char what[SVC_TEXT_MAX];        /* "app hello" or the program's path */
    char user[SVC_NAME_MAX];
    uint32_t state;                 /* enum svc_state */
    uint32_t enabled;               /* 1: started at boot */
    int64_t pid;                    /* while running; else 0 */
    uint32_t restarts;              /* how often it was started again */
    int32_t last_status;            /* its last end: as $? has it (128 + signal), -1 never */
    uint64_t since;                 /* seconds since boot it entered this state */
    char error[SVC_TEXT_MAX];       /* why it failed, or "" */
    uint32_t essential;             /* 1: the system needs it: no stop, no pause */
    uint32_t reserved;
};

struct svc_reply {
    int64_t status;                 /* 0 / index / count, or a RAT_E* code */
    struct svc_info info;
};
