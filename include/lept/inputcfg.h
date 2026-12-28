#pragma once

/*
 * ~/.config/input: the user's keyboard layout and mouse settings.
 *
 *      layout=hu              a keymap name (lib/keymap.h): us uk de fr hu
 *      mouse_speed=5          1 (slow) .. 10 (fast); 5 moves as the mouse reports
 *      left_handed=0          1: the right button is the primary one
 *
 * The desktop reads it at login and hands it to the display server
 * (input_settings_push); the Input settings dialog writes it and pushes it
 * at once. Like lib/appearance.c it uses no libc and no rat_*, so native
 * programs and POSIX ones (the desktop) can both link it.
 */
#include <stdint.h>
#include <rat/window.h>

#ifdef __cplusplus
extern "C" {
#endif

struct input_settings {
    char layout[WIN_INPUT_LAYOUT_MAX];
    int mouse_speed;
    int left_handed;
};

void input_settings_defaults(struct input_settings *s);

/* Defaults, then whatever `path` sets. 0, or a negative RAT_E* when the
   file could not be read (s then holds the defaults). */
int input_settings_load(const char *path, struct input_settings *s);

/* Write s to path (the directory must exist). 0 or a negative RAT_E*. */
int input_settings_save(const char *path, const struct input_settings *s);

/* Hand s to the display server (WIN_INPUT): the session's keyboard and
   mouse change at once. 0, or RAT_EPERM (not the session's user),
   RAT_EINVAL (no such layout), RAT_ENOENT (no display server). */
int64_t input_settings_push(const struct input_settings *s);

#ifdef __cplusplus
}
#endif
