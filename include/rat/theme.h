#pragma once

/*
 * Theme files: the look of the desktop -- colours, a few drawing numbers and
 * icons -- packed into one read-only file per theme,
 *
 *     /usr/share/theme/<codename>.theme
 *
 * so listing that folder lists the themes. A theme is data only: no code of
 * a theme ever runs, so a theme cannot take over the programs that draw with
 * it (the display server, the password prompt). tools/mktheme builds a
 * theme from src/themes/<codename>/ (theme.ini and icons/<name>.bmp); lib/theme.c
 * reads it. The format is in docs/theme_format.md.
 *
 * The lists below are ABI. Their order gives each entry its number, so they
 * only ever grow at the end; a theme that lacks an entry, or leaves it unset,
 * gets the built-in Light value instead. The second column is the entry's
 * key in theme.ini (and an icon's file name, with '_' as '-').
 */

#include <stdint.h>

#define THEME_DIR     "/usr/share/theme"
#define THEME_EXT     ".theme"
#define THEME_FORMAT  1
#define THEME_CODENAME_MAX 32           /* with the NUL; [a-z0-9_-] only */
#define THEME_NAME_MAX     48
#define THEME_VERSION_MAX  16

#define THEME_UNSET_COLOR  0xFF000000u  /* not set: use the built-in one */
#define THEME_UNSET_METRIC INT32_MIN

/* Colours, 0x00RRGGBB. */
#define THEME_COLORS(X) \
    X(WINDOW, window)                   /* a dialog's or app's background */ \
    X(TEXT, text) \
    X(TEXT_DIM, text_dim)               /* hints, disabled items */ \
    X(STRIP, strip)                     /* a header or button bar */ \
    X(RULE, rule)                       /* the line between a strip and the rest */ \
    X(FIELD, field)                     /* a text box or list */ \
    X(OUTLINE, outline)                 /* a control's border */ \
    X(FOCUS, focus)                     /* the focused control's ring */ \
    X(CARET, caret) \
    X(SELECTION, selection)             /* a selected row, focused */ \
    X(SELECTION_TEXT, selection_text) \
    X(SELECTION_DIM, selection_dim)     /* a selected row, not focused */ \
    X(BUTTON, button)                   /* a secondary button (Cancel) */ \
    X(BUTTON_TEXT, button_text) \
    X(DEFAULT_BUTTON, default_button)   /* the default button (OK) */ \
    X(DEFAULT_BUTTON_TEXT, default_button_text) \
    X(SHADOW, shadow)                   /* hard shadows (metric SHADOW) */ \
    X(ACCENT, accent)                   /* slider knobs and other marks */ \
    X(ERROR, error) \
    X(FOLDER, folder)                   /* a drawn folder mark */ \
    X(FILE, file)                       /* a drawn file mark */ \
    X(FOLDER_TEXT, folder_text)         /* a folder's name in a list */ \
    X(SCROLL_TRACK, scroll_track) \
    X(SCROLL_THUMB, scroll_thumb) \
    X(MENU, menu) \
    X(MENU_HOVER, menu_hover) \
    X(MENU_TEXT, menu_text) \
    X(DESKTOP, desktop)                 /* the wallpaper a theme suggests */ \
    X(DESKTOP_TEXT, desktop_text)       /* icon labels */ \
    X(PANEL, panel)                     /* the strip at the top of the screen */ \
    X(PANEL_TEXT, panel_text) \
    X(BORDER, border)                   /* a window's border */ \
    X(TITLE, title)                     /* the focused title bar */ \
    X(TITLE_INACTIVE, title_inactive) \
    X(TITLE_TEXT, title_text) \
    X(CLOSE, close)                     /* the title-bar buttons */ \
    X(MAXIMISE, maximise) \
    X(MINIMISE, minimise) \
    X(INFO, info)                       /* a message box's icon, by level */ \
    X(WARNING, warning) \
    X(DANGER, danger) \
    X(MARK_TEXT, mark_text)             /* the sign on those icons */ \
    X(GROUP, group)                     /* a group box's frame, a separator line */ \
    X(HIGHLIGHT, highlight)             /* the pointed-at option of an open list */ \
    X(TERM_BACKGROUND, term_background) /* the terminal: its default background, */ \
    X(TERM_TEXT, term_text)             /* default text, */ \
    X(TERM_CURSOR, term_cursor)         /* cursor, */ \
    X(TERM_0, term_0)                   /* and the 16 ANSI colours */ \
    X(TERM_1, term_1) \
    X(TERM_2, term_2) \
    X(TERM_3, term_3) \
    X(TERM_4, term_4) \
    X(TERM_5, term_5) \
    X(TERM_6, term_6) \
    X(TERM_7, term_7) \
    X(TERM_8, term_8) \
    X(TERM_9, term_9) \
    X(TERM_10, term_10) \
    X(TERM_11, term_11) \
    X(TERM_12, term_12) \
    X(TERM_13, term_13) \
    X(TERM_14, term_14) \
    X(TERM_15, term_15) \
    X(LOG_BACKGROUND, log_background)   /* the Kernel journal window */ \
    X(LOG_TEXT, log_text)               /* the kernel's own lines */ \
    X(LOG_PROGRAM, log_program)         /* lines from programs: "  [name] ..." */ \
    X(LOG_NOTICE, log_notice)           /* "[...]" notes, such as lost text */ \
    X(CLOCK_BACKGROUND, clock_background)   /* the Clock window */ \
    X(CLOCK_TIME, clock_time)           /* the big digits */ \
    X(CLOCK_DIM, clock_dim)             /* the date and the uptime */

/* Drawing numbers. */
#define THEME_METRICS(X) \
    X(OUTLINE, outline)                 /* a control's border, pixels */ \
    X(BORDER, border)                   /* a window's border, pixels */ \
    X(SHADOW, shadow)                   /* a hard shadow's offset, pixels; 0 none */ \
    X(UPPERCASE, uppercase)             /* 1: button labels in upper case */ \
    X(TITLE_BUTTONS, title_buttons)     /* 0: glyphs, 1: circles */ \
    X(TITLE_RULE, title_rule)           /* a line under the title bar, pixels */

/* Icons, each in any square sizes the theme has. */
#define THEME_ICONS(X) \
    X(FOLDER, folder) \
    X(FOLDER_OPEN, folder_open)         /* "..": the parent folder */ \
    X(FILE, file) \
    X(EXECUTABLE, executable)           /* a program with no icon of its own */ \
    X(PDF, pdf) \
    X(IMAGE, image) \
    X(ARCHIVE, archive) \
    X(TRASH, trash) \
    X(TRASH_FULL, trash_full) \
    /* App icons, named as the Icon= of .desktop files: a theme's own \
       picture for /usr/share/icons/<name>.bmp. No fallback. */ \
    X(APPMAN, appman) \
    X(LEPTGP, leptgp) \
    X(DOOM, doom) \
    X(EDIT, edit) \
    X(MDEDIT, mdedit) \
    X(MONITOR, monitor) \
    X(SYSMON, sysmon) \
    X(PLAY, play) \
    X(LINKS, links) \
    X(NETSURF, netsurf) \
    X(SETTINGS, settings) \
    X(FILES, files) \
    X(TERMINAL, terminal) \
    X(PAINT, paint) \
    X(EPUBREADER, epubreader) \
    X(CALC, calc) \
    X(CLOCK, clock)

#define THEME_I_FIRST_APP THEME_I_APPMAN    /* app icons from here on */

#define THEME_ENUM_C(id, key) THEME_C_##id,
#define THEME_ENUM_M(id, key) THEME_M_##id,
#define THEME_ENUM_I(id, key) THEME_I_##id,
enum theme_color  { THEME_COLORS(THEME_ENUM_C)  THEME_C_COUNT };
enum theme_metric { THEME_METRICS(THEME_ENUM_M) THEME_M_COUNT };
enum theme_icon   { THEME_ICONS(THEME_ENUM_I)   THEME_I_COUNT };
#undef THEME_ENUM_C
#undef THEME_ENUM_M
#undef THEME_ENUM_I

/* The file, little-endian. After the header (at the offsets it gives): the
   colours (uint32 each), the metrics (int32 each), the icon directory, and
   the icons' pixels (R, G, B, A bytes, rows top to bottom). */
struct theme_file_header {
    char     magic[4];                  /* "LTHM" */
    uint16_t format;                    /* THEME_FORMAT */
    uint16_t header_size;               /* sizeof(struct theme_file_header) */
    char     codename[THEME_CODENAME_MAX];  /* = the file's name */
    char     name[THEME_NAME_MAX];      /* shown to people */
    char     version[THEME_VERSION_MAX];    /* "2027.1" */
    uint32_t ncolors, colors_off;
    uint32_t nmetrics, metrics_off;
    uint32_t nicons, icons_off;
    uint32_t file_size;
    uint32_t reserved;
};

struct theme_icon_entry {
    uint16_t id;                        /* THEME_I_* */
    uint16_t size;                      /* the size it is drawn for */
    uint16_t width, height;
    uint32_t offset;                    /* of width * height * 4 bytes */
};

_Static_assert(sizeof(struct theme_file_header) == 136, "theme header is ABI");
_Static_assert(sizeof(struct theme_icon_entry) == 12, "theme icon entry is ABI");
