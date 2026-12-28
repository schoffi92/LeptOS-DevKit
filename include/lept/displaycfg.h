#pragma once

/*
 * The screen mode a user (~/.config/display) or the login screen
 * (/etc/display) wants:
 *
 *      width=1280
 *      height=1024
 *      lock_after=10
 *
 * lock_after: lock the screen after that many minutes without a key or a
 * mouse movement; 0 or missing: never (the desktop checks, WIN_IDLE). The
 * login screen's file has no use for it.
 * The desktop applies the user's at login; the greeter applies
 * /etc/display when it shows the login screen; the Display settings
 * (/bin/displayset) write the user's. A missing file, or a mode the display
 * cannot show, leaves the screen as it is. Like lib/inputcfg.c it uses no
 * libc and no rat_*, so native programs and POSIX ones (the desktop) can
 * both link it.
 */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct display_settings {
    int width, height;              /* 0 x 0: none set */
    int lock_after;                 /* minutes, 0 = never (0..DISPLAY_LOCK_MAX) */
};

#define DISPLAY_LOCK_MAX 1440       /* a day */

/* What `path` sets (0 x 0 if nothing). 0, or a negative RAT_E* when the
   file could not be read. */
int display_settings_load(const char *path, struct display_settings *s);

/* Write s to path (the directory must exist). 0 or a negative RAT_E*. */
int display_settings_save(const char *path, const struct display_settings *s);

/* Switch the screen to s (WIN_SET_MODE), if it sets a mode: 0 (also when it
   sets none), or a negative RAT_E* (RAT_EPERM: not the session's user;
   RAT_EINVAL: a mode the display cannot show). */
int display_settings_apply(const struct display_settings *s);

#ifdef __cplusplus
}
#endif
