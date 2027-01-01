#pragma once

/*
 * libgfx: windows and drawing for programs (the thin client side of the
 * window protocol, rat/window.h).
 *
 *   struct gfx_window w;
 *   gfx_open(&w, 300, 200, "Hello");          a window, 300x200
 *   gfx_fill(&w, 0, 0, 300, 200, 0xFFFFFF);   draw into its pixels...
 *   gfx_text(&w, 10, 10, "hi", 0x000000, 2);
 *   gfx_show(&w);                             ...and show what changed
 *   gfx_wait(&w, &event);                     keys, mouse, close
 */

#include <stdint.h>
#include <stddef.h>
#include <rat/window.h>
#include <rat/abi.h>
#include <rat/rfn.h>
#include <rat/appearance.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A font for gfx_set_font; NULL means the font compiled into libgfx (font4x8).
   Two kinds:
     MONO  a fixed-cell bitmap font (font4x8, or a .rfn file) -- one byte per
           glyph row, width <= 8, drawn as solid pixels.
     GRAY  a proportional, anti-aliased font: each glyph is an 8-bit coverage
           bitmap with its own size, bearings and advance, alpha-blended over
           the background. Produced by rasterizing a TrueType font (lib/ttf.c)
           or by loading a baked gray font file. */
#define GFX_FONT_MONO 0
#define GFX_FONT_GRAY 1
#define GFX_GLYPHS    CHARSET_MAX           /* rat/charset.h: ASCII, Latin-1,
                                               Latin Extended-A and a few more */
/* Coverage pool for a gray font: all 342 characters of a 54 px face (a
   32 px reading font's headings) fit. */
#define GFX_COV_MAX   (512 * 1024)

struct gfx_glyph {
    uint32_t off;                           /* start in cov[] */
    uint8_t  w, h;                          /* coverage bitmap size */
    int8_t   xoff, yoff;                    /* top-left from pen/baseline */
    uint8_t  advance;                       /* pen advance, pixels */
};

struct gfx_font {
    int mode;                               /* GFX_FONT_MONO or GFX_FONT_GRAY */
    int width, height, first, count;        /* mono: cell size */
    int ascent;                             /* gray: top-of-line to baseline */
    uint8_t bits[RFN_MAX_GLYPHS * RFN_MAX_HEIGHT];      /* mono glyph rows */
    struct gfx_glyph glyph[GFX_GLYPHS];                 /* gray metrics */
    uint8_t cov[GFX_COV_MAX];                           /* gray coverage */
};

struct gfx_window {
    uint64_t display;           /* the display server's pid */
    uint32_t id;                /* the window's number */
    uint32_t *pixels;           /* XRGB, width pixels per line */
    int width, height;
    int x, y;                   /* where the server placed us, on screen */
    uint64_t shm_address;
    uint64_t shm_id;            /* the pixels' shared memory object */
    /* Damage collected since the last gfx_show: one bounding rectangle. */
    int dirty_x0, dirty_y0, dirty_x1, dirty_y1;
    struct gfx_font *font;      /* NULL = the built-in font4x8 */
};

/* Colours are 0xRRGGBB. */

int gfx_open(struct gfx_window *w, int width, int height, const char *title);
/* The same, with a wished position for the content's top-left corner. */
int gfx_open_at(struct gfx_window *w, int x, int y, int width, int height, const char *title);

/* A window the user can maximise and restore: its size changes. gfx_wait
   then returns WIN_EVENT_RESIZE, with the window already at the new size
   (width, height, a new pixels buffer holding the old picture top-left):
   lay out and draw everything again, then gfx_show. */
int gfx_open_resizable(struct gfx_window *w, int width, int height, const char *title);
/* The same, with a wished position (as gfx_open_at). */
int gfx_open_resizable_at(struct gfx_window *w, int x, int y, int width, int height,
                          const char *title);

/* A fixed-size dialog: a title bar with only a close box (no minimise or
   maximise). For message boxes, pickers and other transient dialogs. */
int gfx_open_dialog(struct gfx_window *w, int width, int height, const char *title);

/* The same for a program that is itself a dialog of the one that started it
   and waits for it (/bin/msgbox, /bin/filedlg): that program's windows stay
   behind this one and take no clicks until it closes. */
int gfx_open_modal(struct gfx_window *w, int width, int height, const char *title);

/* A borderless overlay (right-click menu, tooltip) at (x,y); stacks on top.
   Dismiss it (gfx_close) when it loses focus (WIN_EVENT_FOCUS, focused == 0). */
int gfx_open_plain(struct gfx_window *w, int x, int y, int width, int height, const char *title);

/* A notification's window (libgfx 2.5), for the notification service: a
   borderless window above every other, which never takes the keyboard
   (clicks still reach it), and is hidden while the screen is locked. */
int gfx_open_toast(struct gfx_window *w, int x, int y, int width, int height, const char *title);

/* Notifications (libgfx 2.5): a toast in the corner of the screen for a few
   seconds, shown by the session's notification service (notifyd). title:
   one line; body: up to a few lines, or NULL; icon: the path of an image
   (PNG, JPEG...; drawn 40x40), or NULL. 0 when it is shown, or a negative
   error: RAT_ENOENT if this session has no notification service. The
   _full form also names the app (shown small, above the title) and the
   time it stays, in ms (0: the default, 5 s). */
int gfx_notify(const char *title, const char *body, const char *icon);
int gfx_notify_full(const char *app, const char *title, const char *body, const char *icon,
                    int ms);

/* A borderless, back-pinned window filling the desktop area (below the top
   strip). The server chooses its size; w->width and w->height hold it. */
int gfx_open_desktop(struct gfx_window *w, const char *title);

/* The usable screen size (below the top strip). 0, or a negative error. */
int gfx_screen_size(int *width, int *height);

/* Screenshots (libgfx 2.3): what is WIN_SHOT_SCREEN (the whole screen) or
   WIN_SHOT_ACTIVE (the focused window with its frame); see WIN_SHOT in
   rat/window.h. gfx_screenshot_size gives the picture's size now;
   gfx_screenshot copies it into pixels (XRGB, 0x00RRGGBB, rows with no
   padding), which holds max_pixels, and sets *width and *height to what it
   copied. RAT_EINVAL: the buffer is too small (the screen may have changed
   size since: ask again). Only the session's user or root may (RAT_EPERM);
   RAT_EBUSY while the password prompt is up. 0, or a negative RAT_E* code. */
int gfx_screenshot_size(int what, int *width, int *height);
int gfx_screenshot(int what, uint32_t *pixels, size_t max_pixels, int *width, int *height);

/* Milliseconds since the last key or mouse movement (WIN_IDLE, libgfx
   2.4): 0 and *ms, or a negative RAT_E* (RAT_EPERM: not the session's
   user or root). */
int gfx_idle_ms(uint64_t *ms);

/* The screen modes the display can switch to, and the one it is in
   (WIN_MODES): fills *out; 0, or a negative RAT_E* code. */
int gfx_screen_modes(struct win_modes_reply *out);

/* Switch the screen mode (WIN_SET_MODE): allowed to the session's user and
   root. Windows then get WIN_EVENT_SCREEN (and some WIN_EVENT_RESIZE).
   0, or a negative RAT_E* code (the mode stays as it was). */
int gfx_set_screen_mode(int width, int height);
void gfx_close(struct gfx_window *w);

/* Ask the server to focus (and raise) this window -- a new window has no
   keyboard focus until it is clicked, so a dialog asks for it on open.
   Returns 0, or a negative error. */
int gfx_request_focus(struct gfx_window *w);

/* Take (on != 0) or release a full input grab -- a screen lock. Root only;
   the server keeps the window focused and on top and routes all input to it. */
int gfx_grab(struct gfx_window *w, int on);

/* Whose session starts now (WIN_LOGIN): only that user, and root, may open the
   desktop window. WIN_NO_SESSION: nobody else. Root only (the greeter). */
int gfx_login_user(uint32_t uid);

/* The pointer over a window (a game): GFX_POINTER_HIDE hides it over the
   content; GFX_POINTER_RELATIVE holds it (hidden, still) and sends every
   movement as a WIN_MOUSE_MOVE with dx, dy: mouse look. The window must
   have the focus (RAT_EBUSY). The server lets go on focus loss, a Super
   key, the lock or the password prompt, and says so (WIN_EVENT_CAPTURE,
   captured 0). 0 for mode: neither. Returns 0 or a negative RAT_E*. */
#define GFX_POINTER_HIDE     WIN_CAPTURE_HIDE
#define GFX_POINTER_RELATIVE WIN_CAPTURE_RELATIVE
int gfx_capture_pointer(struct gfx_window *w, int mode);

/* Put the pointer at (x, y) in the window (focused; window coordinates).
   The window gets a WIN_MOUSE_MOVE there. 0, or RAT_EBUSY if not focused. */
int gfx_warp_pointer(struct gfx_window *w, int x, int y);

/* Another title for the window: the first WINDOW_TITLE_MAX - 1 bytes of
   it, whole characters. 0 or a negative RAT_E*. */
int gfx_set_title(struct gfx_window *w, const char *title);

/* Hand the display server a look to draw (desktop background, title bars).
   The server accepts it only from the session's own user. Returns 0 or a
   negative RAT_E*. */
int gfx_set_appearance(struct gfx_window *w, const struct appearance *look,
                       const struct appearance_chrome *chrome);   /* chrome: NULL = none */

/* File dialogs. Each spawns /bin/filedlg, blocks until the user is done
   (modal), and on OK fills `out` with the chosen absolute path and returns 0;
   returns 1 if cancelled, or a negative error. `filter` is a comma-separated
   extension list (".bmp,.png") or "*"; `startdir` an absolute path or NULL
   (the user's home); when saving it may end in a file name to offer. */
int gfx_file_dialog(const char *mode, const char *filter, const char *startdir,
                    char *out, size_t outsz);
int gfx_open_file(const char *filter, const char *startdir, char *out, size_t sz);
int gfx_save_file(const char *filter, const char *startdir, char *out, size_t sz);
int gfx_pick_folder(const char *startdir, char *out, size_t sz);

/* Message boxes (level info/warning/error, buttons ok/okcancel/yesno/
   continueabort). gfx_message returns the button: 0 = OK/Yes/Continue,
   1 = Cancel/No/Abort. "\n" in msg starts a new line. */
int  gfx_message(const char *level, const char *buttons, const char *msg);
void gfx_info(const char *msg);
void gfx_warning(const char *msg);
void gfx_error(const char *msg);
int  gfx_confirm(const char *msg);                 /* returns 1 for Yes, 0 for No */

/* One-line text input: 0 and fills out on OK, 1 if cancelled. */
int gfx_input(const char *prompt, const char *initial, char *out, size_t sz);

/* Colour picker (a form: /usr/share/forms/colorpick.ui): 0 and sets *out
   (0xRRGGBB) on OK, 1 if cancelled. */
int gfx_pick_color(uint32_t initial, uint32_t *out);

/* The standard form dialog (/bin/formdlg): shows a Qt Designer form (the
   subset in docs/form_dialog.md). `ui` is a .ui file's path, or the XML text
   itself (starting with '<'). `values`: a key=value file whose values fill the
   form and which gets the new ones on OK (other keys kept), or NULL. Returns 0
   and fills `out` with every field as key=value lines, 1 if cancelled, -2 if
   the form is bad (the dialog has said why), or another negative error. */
int gfx_form(const char *ui, const char *values, char *out, size_t sz);

/* One value from gfx_form's result: 1 and fills `out` if `name` is there. */
int gfx_form_get(const char *result, const char *name, char *out, size_t sz);

/* File-properties window for an absolute path (/bin/props); modal: returns
   when the user closes it (its exit code), or a negative error. */
int gfx_show_properties(const char *path);

/* A text style: an optional colour, a font family (a path in /usr/share/font,
   "" = the built-in font), and a pixel size. Used for per-section styling. */
struct gfx_font_style {
    int      color_on;          /* 0 = inherit the caller's default colour */
    uint32_t color;             /* 0xRRGGBB, used only when color_on */
    char     family[160];       /* font path, or "" for the built-in font */
    int      size;              /* pixel size (TrueType) / nominal (bitmap) */
    int      bold;              /* synthesized by over-drawing */
    int      italic;           /* synthesized by shearing */
};

/* Font-style picker (font, size, bold/italic, colour): edits *io in place.
   A form dialog (/usr/share/forms/fontstyle.ui via gfx_form). Returns 0 on
   OK, 1 if cancelled, or a negative error. */
int gfx_pick_font_style(struct gfx_font_style *io);
/* The same, offering only the fonts whose file names end in one of `filter`'s
   suffixes (".ttf": TrueType only, for callers that cannot draw the .rfn /
   .rfn2 bitmap fonts). NULL or "" offers every font. */
int gfx_pick_font_style_filter(struct gfx_font_style *io, const char *filter);

/* Fonts. gfx_load_font reads a .rfn file into *f (0, or a negative error).
   gfx_set_font makes gfx_text draw with it; NULL restores the built-in font.
   gfx_pick_font runs the font dialog (a form: /usr/share/forms/fontpick.ui):
   0 and fills `out` with the chosen font's path on OK, 1 if cancelled; a
   .ttf comes back baked (/bin/fontbake) to an RFN2 for an 8x16 cell. */
int  gfx_load_font(const char *path, struct gfx_font *f);
void gfx_set_font(struct gfx_window *w, struct gfx_font *f);
int  gfx_pick_font(char *out, size_t sz);
/* Like gfx_pick_font but returns the chosen font's *source* path (e.g. a .ttf),
   without baking it to a fixed-size RFN -- for callers that rasterize the font
   themselves at their own size. 0 and fills out on OK, 1 if cancelled. */
int  gfx_pick_font_src(char *out, size_t sz);
/* gfx_pick_font_src offering only fonts whose file names end in one of
   `filter`'s suffixes, e.g. ".ttf" (no bitmap .rfn/.rfn2 fonts). NULL or ""
   offers every font. */
int  gfx_pick_font_src_filter(const char *filter, char *out, size_t sz);
/* Bake a TrueType font, 16 pixels tall, into an RFN2 bitmap font written
   to `out`, by running /bin/fontbake. mono_w > 0 puts every character in a
   cell that wide (the terminal's 8: a grid of cells); 0 keeps the font's own
   widths (UI text, measured with gfx_text_width). A proportional font in a
   fixed cell spreads narrow letters apart and runs wide ones together, so
   use 0 unless the program draws a grid. 0, or < 0 if it failed. */
int  gfx_bake_font(const char *ttf, const char *out, int mono_w);

void gfx_fill(struct gfx_window *w, int x, int y, int width, int height, uint32_t color);

/* Blit an RGBA image (sw*sh, 4 bytes/pixel in R,G,B,A order) into the window
   rect (dx,dy,dw,dh), scaled nearest-neighbour and alpha-blended; clipped. */
void gfx_blit(struct gfx_window *w, int dx, int dy, int dw, int dh,
              const uint8_t *src, int sw, int sh);

/* Scaling a picture that changes all the time, a game's or a film's frames
   (libgfx 2.10). gfx_fit says where a picture of sw x sh goes in a box of
   w x h, in its middle: GFX_FIT_NONE at its own size (x and y are negative
   if it is bigger: what is outside is cut off), GFX_FIT_KEEP as big as it
   fits with its proportions kept, GFX_FIT_FILL over the whole box. 0 if a
   size is not positive. */
#define GFX_FIT_NONE 0
#define GFX_FIT_KEEP 1
#define GFX_FIT_FILL 2
int gfx_fit(int sw, int sh, int w, int h, int mode, int *x, int *y, int *fw, int *fh);

/* Draw the picture src (0x??RRGGBB: B, G, R, unused in memory; stride
   pixels from one row to the next) over the window's rectangle (dx, dy,
   dw, dh), at any size. smooth: neighbouring pixels are mixed; 0 takes the
   nearest, for sharp edges, which is best at 2x, 3x... clip: draw only
   inside this box of the window; NULL: all of it. */
struct gfx_box { int x, y, w, h; };
void gfx_scale(struct gfx_window *w, const struct gfx_box *clip, int dx, int dy, int dw, int dh,
               const uint32_t *src, int sw, int sh, int stride, int smooth);

/* Mark a rectangle changed after writing its pixels directly (through
   w->pixels), so the next gfx_show sends it. */
void gfx_damage(struct gfx_window *w, int x, int y, int width, int height);
void gfx_text(struct gfx_window *w, int x, int y, const char *s, uint32_t color, int scale);

/* The pixel width gfx_text would draw for `s` at `scale` in the current font,
   and the scale ordinary UI text should use (1 for a grayscale font, else 2). */
int gfx_text_width(struct gfx_window *w, const char *s, int scale);
int gfx_font_scale(struct gfx_window *w);

/* Tell the display server about everything drawn since the last call. */
void gfx_show(struct gfx_window *w);

/* What gfx_wait returns: an event from the display server for this window
   (WIN_EVENT_*), or one of these. */
#define GFX_EVENT_TIMEOUT 1     /* gfx_wait_timeout: the time ran out */
#define GFX_EVENT_MESSAGE 2     /* some other message: see from, message */

struct gfx_event {
    int type;                   /* WIN_EVENT_* or GFX_EVENT_* */
    struct input_key key;       /* WIN_EVENT_KEY */
    int x, y, buttons, kind;    /* WIN_EVENT_MOUSE */
    union {                     /* one int: the struct keeps its size (ABI) */
        int focused;            /* WIN_EVENT_FOCUS */
        int wheel;              /* WIN_EVENT_MOUSE, kind WIN_MOUSE_WHEEL: notches,
                                   positive towards the user (scroll down) */
        struct {                /* WIN_EVENT_MOUSE, kind WIN_MOUSE_MOVE: how far */
            short dx, dy;       /* the mouse moved (while captured: the pointer
                                   stays, only these change) */
        };
        int captured;           /* WIN_EVENT_CAPTURE: 0, the server let go */
    };
    int hotkey;                 /* WIN_EVENT_HOTKEY: a WIN_HOTKEY_* id */
    char theme[WIN_LOOK_THEME_MAX]; /* WIN_EVENT_LOOK: the new theme's codename */
    int width, height;          /* WIN_EVENT_RESIZE: the window's new size;
                                   WIN_EVENT_SCREEN: the new usable screen */
    int64_t from;               /* GFX_EVENT_MESSAGE: the sender... */
    struct rat_message message; /* ...and the message */
};

/* The character a key event typed, as UTF-8 in out (room for 5 bytes; it
   ends with a NUL). Returns the number of bytes: 0 when the key types
   nothing (a release, Shift, an arrow, a dead key waiting for its letter).
   The letter follows the user's keyboard layout: an o with a double acute
   is 2 bytes. */
int gfx_key_utf8(const struct input_key *k, char out[5]);

/* Wait for the next event: for this window, or any other message. */
void gfx_wait(struct gfx_window *w, struct gfx_event *ev);

/* The same, but for at most timeout_ms (then GFX_EVENT_TIMEOUT). */
void gfx_wait_timeout(struct gfx_window *w, struct gfx_event *ev, uint64_t timeout_ms);

/* When the last mouse event was made, in milliseconds of sys_clock: not
   when the program came to handle it. For double clicks: those of a program
   that was busy come late, both at once or far apart. */
uint64_t gfx_event_ms(void);

/* For a program that receives messages itself (several windows, a poll
   that must not wait: sys_receive_poll): what one message from `from`
   means for window w. GFX_MSG_EVENT: *ev says (a GFX_EVENT_MESSAGE if it
   is not the display's); GFX_MSG_TAKEN: it only updated w (moved);
   GFX_MSG_OTHER_WINDOW: it is the display's, for another window -- offer
   it to that one. A resize is answered here, as gfx_wait does. */
#define GFX_MSG_OTHER_WINDOW (-1)
#define GFX_MSG_TAKEN        0
#define GFX_MSG_EVENT        1
int gfx_handle_message(struct gfx_window *w, int64_t from, const struct rat_message *msg,
                       struct gfx_event *ev);

#ifdef __cplusplus
}
#endif
