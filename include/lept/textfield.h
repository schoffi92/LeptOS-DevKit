/*
 * textfield.h - a one-line text field: its text, caret and selection, keys,
 * mouse, clipboard and drawing. Every one-line field in LeptOS uses it, so
 * they all edit alike.
 *
 * The text is UTF-8 in the caller's buffer (NUL-terminated); the caret and
 * the selection's other end (the anchor) are byte offsets, always at a
 * character's start. The selection is the text between them.
 *
 *   keys   Left/Right (a character), Home/End; with Shift they select.
 *          Backspace/Delete remove the selection or a character; typing
 *          replaces the selection. Ctrl-A selects all; Ctrl-C/X/V copy,
 *          cut and paste through the system clipboard (clip.h).
 *   mouse  a press places the caret, a drag selects, a double press selects
 *          a word. (Positions come from the last tf_draw.)
 *
 * The caller keeps Enter, Escape and Tab: tf_key leaves them alone.
 *
 *   struct textfield tf;
 *   tf_init(&tf, buf, sizeof buf);
 *   ...  if (tf_key(&tf, &ev.key)) redraw();
 *   ...  tf_draw(&win, &tf, x, y, width, h, &style, focused);
 */
#ifndef TEXTFIELD_H
#define TEXTFIELD_H

#include <stddef.h>
#include <stdint.h>
#include "gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

struct textfield {
    char *buf;                  /* the caller's buffer, NUL-terminated */
    size_t cap;                 /* its size, the NUL included */
    size_t len;                 /* bytes of text */
    size_t cur, anchor;         /* the caret, and the selection's other end */
    int maxchars;               /* at most this many characters; 0: as fit */
    const char *reject;         /* ASCII characters it refuses ("/"), or NULL */
    int password;               /* shown as a star a character; no copy/cut */

    /* Kept by tf_draw for the mouse and for scrolling. */
    size_t first;               /* the first character in view */
    int x, y, width, h, scale;
    struct gfx_window *win;
    int dragging;
    uint64_t last_press;        /* ms: a second press soon after selects a word */
};

/* What tf_key and tf_mouse did: 0 when the event was not the field's. */
enum { TF_IGNORED = 0, TF_MOVED = 1, TF_CHANGED = 2 };

struct tf_style {
    uint32_t text, sel, sel_text, caret;
    int caret_w;                /* the caret's width in pixels */
    int scale;                  /* gfx_text's scale */
};

/* Start a field on buf (cap bytes), keeping the text already there; the
   caret goes to its end. */
void tf_init(struct textfield *t, char *buf, size_t cap);

/* Replace the text (cut to fit), caret at the end, nothing selected. */
void tf_set(struct textfield *t, const char *s);

/* After the caller changed buf itself: take its length again. */
void tf_sync(struct textfield *t);

int tf_has_selection(const struct textfield *t);
void tf_select_all(struct textfield *t);

/* A key event (presses only; releases return TF_IGNORED). */
int tf_key(struct textfield *t, const struct input_key *k);

/* A mouse event in window coordinates. A press outside the field returns
   TF_IGNORED (and ends a drag); the caller decides about the focus. */
int tf_mouse(struct textfield *t, const struct gfx_event *ev);

/* Whether (x, y) falls on the field as last drawn. */
int tf_hit(const struct textfield *t, int x, int y);

/* Draw the text with its top-left at (x, y), in at most `width` pixels
   (scrolled so the caret shows); the selection band and the caret are `h`
   pixels tall from y. The caret only when focused; the selection is drawn
   either way. The background is the caller's. */
void tf_draw(struct gfx_window *w, struct textfield *t, int x, int y, int width, int h,
             const struct tf_style *s, int focused);


#ifdef __cplusplus
}
#endif
#endif
