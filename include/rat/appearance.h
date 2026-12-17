#pragma once

/*
 * The look of the desktop: the colours and font chosen in the Appearance
 * app and stored, per user, in ~/.config/appearance.
 *
 * Only three colours and the font are picked directly; the theme, named by
 * `theme_name` (a file in /usr/share/theme, see <rat/theme.h>), gives every
 * other colour and drawing number, so a change of look is one choice rather
 * than a dozen colour pickers.
 *
 * The struct is ABI: the desktop reads the file and hands the result to the
 * display server in a WIN_APPEARANCE message, because the display server is
 * started by the kernel before any filesystem is up and so cannot read the
 * file itself.
 */

#include <stdint.h>

#define APPEARANCE_FONT_MAX 112
#define APPEARANCE_THEME_NAME_MAX 32    /* = THEME_CODENAME_MAX (<rat/theme.h>) */

struct appearance {
    uint32_t reserved;                  /* 0. Was the theme as a number (0 dark,
                                           1 light, 2 retro) before theme files;
                                           kept so the struct keeps its layout */
    uint32_t desktop_bg;                /* 0x00RRGGBB */
    uint32_t titlebar;                  /* the focused title bar */
    uint32_t titlebar_text;             /* title-bar text */
    char     font[APPEARANCE_FONT_MAX]; /* a baked .rfn/.rfn2 path; "" = built-in */
    char     theme_name[APPEARANCE_THEME_NAME_MAX];  /* the theme file's codename:
                                           /usr/share/theme/<theme_name>.theme */
};

_Static_assert(sizeof(struct appearance) == 160, "struct appearance is ABI");

/* The current, hard-coded dark look, used until a file says otherwise. */
#define APPEARANCE_DEFAULT_DESKTOP_BG    0x2B4F72
#define APPEARANCE_DEFAULT_TITLEBAR      0x3A6EA5
#define APPEARANCE_DEFAULT_TITLEBAR_TEXT 0xFFFFFF

/* WIN_APPEARANCE: the desktop tells the display server the look to draw.
   The server believes it only from the session's own user (see display.c). */
#define WIN_APPEARANCE 6                /* (5 is WIN_GRAB) */

/* The window chrome from the user's theme file, which the server cannot
   read itself (it starts before the filesystem): the desktop opens the theme
   and sends these with the look. Colours 0x00RRGGBB; see <rat/theme.h> for
   what each is. */
struct appearance_chrome {
    uint32_t set;                       /* 1: filled from a theme; 0: the server
                                           keeps its built-in dark chrome */
    uint32_t panel, panel_text;         /* the strip at the top of the screen */
    uint32_t border;                    /* window borders, title rules, rings */
    uint32_t title, title_inactive, title_text;
    uint32_t close, maximise, minimise; /* title-bar buttons */
    int32_t  border_width;              /* pixels */
    int32_t  title_buttons;             /* 0: glyphs, 1: circles */
    int32_t  title_rule;                /* a line under the title bar (and the
                                           strip), pixels; 0 none */
};

_Static_assert(sizeof(struct appearance_chrome) == 52, "struct appearance_chrome is ABI");

struct win_appearance_request {
    uint32_t op;                        /* WIN_APPEARANCE */
    uint32_t pad;                       /* keep `look` 8-byte aligned */
    struct appearance look;
    struct appearance_chrome chrome;
};

struct win_appearance_reply {
    int32_t status;                     /* 0, or a negative RAT_E* code */
};
