#pragma once

#include "gfx.h"
#include "theme.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The look of the small system dialogs -- message box, input box, file
 * dialog, properties, run-as -- and Files, from the user's theme file
 * (/usr/share/theme/<codename>.theme, see theme.h).
 *
 * struct ui_theme names each colour by its job and carries the drawing
 * numbers the helpers below follow. A theme whose outline metric is 2 or
 * more is drawn "outlined", as Retro is: thick ink outlines, hard shadows,
 * upper-case labels as its metrics say. Light and Dark keep the flat look.
 */

struct ui_theme {
    int outlined;           /* thick outlines: theme_metric(OUTLINE) >= 2 */
    int line;               /* the outline's width, when outlined */
    int shadow;             /* a hard shadow's offset; 0 none */
    int uppercase;          /* button labels in upper case */
    uint32_t ink;           /* outlines and shadows */
    uint32_t bg;            /* the dialog */
    uint32_t strip;         /* a header or button bar */
    uint32_t rule;          /* the line between a strip and the rest */
    uint32_t text, dim;     /* text; secondary text */
    uint32_t field;         /* a text box or list */
    uint32_t sel, onsel;    /* a selected row; its text */
    uint32_t caret;
    uint32_t btn, btn_text;         /* a secondary button (Cancel) */
    uint32_t primary, primary_text; /* the default button (OK) */
    uint32_t dir, file;     /* drawn folder and file marks */
    uint32_t dir_text;      /* a folder's name */
    uint32_t sb_track, sb_thumb;
    uint32_t menu, menu_text, menu_hover;
    uint32_t info, warning, danger, mark_text;  /* message-box icons */
    uint32_t error;
};

/* Fill `t` from a theme. */
void ui_theme_from(struct ui_theme *t, const struct theme *th);

/* The current user's look: the theme named in ~/.config/appearance (the
   built-in Light if none). It finds the home directory with user_home()
   (libc.so). It keeps the theme, for ui_file_icon. */
void ui_theme_load(struct ui_theme *t);

/* The same for the theme `codename`: for WIN_EVENT_LOOK, which names the
   session's new theme (gfx_event.theme). */
void ui_theme_use(struct ui_theme *t, const char *codename);

/* The icon for a directory entry from the theme ui_theme_load read (see
   theme_file_icon), or NULL: the theme has none, so draw a mark instead. */
const struct theme_image *ui_file_icon(const char *name, int dir, int exec, int size);

/* A frame `th` pixels thick, inside x, y, w, h. */
void ui_outline(struct gfx_window *w, int x, int y, int wd, int h, int th, uint32_t c);

/* UTF-8 text in capitals, in place: ASCII and the accented Latin letters
   (e-acute, o-double-acute, u-umlaut...), each as long as its small one. */
void ui_capitals(char *s);

/* A push button with its label centred (upper case if the theme says). */
void ui_button(struct gfx_window *w, const struct ui_theme *t, int x, int y, int wd, int h,
               const char *label, int primary, int scale);

/* A text box's background and border; the caller draws the text. */
void ui_field(struct gfx_window *w, const struct ui_theme *t, int x, int y, int wd, int h);

/* A text field (textfield.h) in its box: ui_field, then the text, its
   selection and (when focused) the caret, 5 pixels in from the left. */
struct textfield;
void ui_textfield(struct gfx_window *w, const struct ui_theme *t, struct textfield *tf,
                  int x, int y, int wd, int h, int scale, int focused);

/* A header (rule below) or button bar (rule above) strip. */
void ui_strip(struct gfx_window *w, const struct ui_theme *t, int x, int y, int wd, int h,
              int rule_on_top);

/* An icon square: a folder or file mark, or a coloured badge, outlined
   when the theme is. */
void ui_badge(struct gfx_window *w, const struct ui_theme *t, int x, int y, int wd, int h,
              uint32_t fill);

#ifdef __cplusplus
}
#endif
