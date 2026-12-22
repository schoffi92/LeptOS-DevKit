#pragma once

#include <stdint.h>

/*
 * The notification protocol, between programs and the session's
 * notification service, notifyd (registered as "@notify": a user's
 * service; started with the session, /etc/session). Programs use gfx_notify (lib/gfx.h) instead.
 *
 * NOTIFY_SHOW is a call: notifyd answers at once, then shows the
 * notification as a toast in the corner of the screen for `ms` (0: 5 s).
 * Only programs of the session's user (and root) may show one. Every text
 * ends with a 0 within its field; icon is the path of an image the
 * session's user may read, or "".
 */

#define NOTIFY_NAME "@notify"

#define NOTIFY_SHOW 1

#define NOTIFY_APP_MAX   32
#define NOTIFY_TITLE_MAX 96
#define NOTIFY_BODY_MAX  320
#define NOTIFY_ICON_MAX  160

struct notify_request {
    uint32_t op;                        /* NOTIFY_SHOW */
    uint32_t ms;                        /* how long it stays; 0: the default */
    char app[NOTIFY_APP_MAX];           /* who says it, or "" */
    char title[NOTIFY_TITLE_MAX];
    char body[NOTIFY_BODY_MAX];         /* "" for none; "\n" starts a line */
    char icon[NOTIFY_ICON_MAX];         /* an image's path, or "" */
};

struct notify_reply {
    int32_t status;                     /* 0, or RAT_EINVAL, RAT_EPERM */
    uint32_t id;                        /* the notification's number */
};
