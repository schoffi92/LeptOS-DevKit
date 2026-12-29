#pragma once

#include <stdint.h>

/*
 * Protocol of the input service, inputd (registered as "input"): keyboard
 * and mouse, from every input driver (ps2, and later USB).
 *
 * It has one listener, the display server, which gets an INPUT_KEY or
 * INPUT_MOUSE message for every key and every mouse movement or button
 * change: passwords too, so nobody else may listen. Programs get their
 * keys from the display server, when their window has the focus. The
 * display server asks with a call (INPUT_LISTEN), because a call, unlike a
 * message, says who makes it: RAT_EPERM if that is not root, RAT_EBUSY
 * while there is a listener.
 *
 * Drivers feed inputd with calls (sys_call "input", struct input_feed;
 * the reply is one int64_t: 0, or RAT_EPERM if the caller is not root).
 * A key is fed raw: its PC set-1 scancode, the E0 flag, pressed or
 * released -- once per press, never the keyboard's own repeats. inputd
 * keeps the modifiers (all keyboards together), Caps Lock, and repeats a
 * held key itself: INPUT_REPEAT_DELAY_MS, then every INPUT_REPEAT_MS.
 */

enum input_message_type {
                            /* 1 was INPUT_SUBSCRIBE, open to anyone */
    INPUT_KEY       = 2,    /* input -> client: data holds a struct input_key */
    INPUT_MOUSE     = 3,    /* input -> client: data holds a struct input_mouse */
};

struct input_key {
    uint8_t scancode;   /* PC scancode set 1, without the release bit */
    uint8_t pressed;    /* 1 = pressed (or repeating), 0 = released */
    char ascii;         /* the character if it is ASCII, else 0 */
    uint8_t extended;   /* 1 = an E0-prefixed key (arrows, right ctrl, ...) */
    uint8_t modifiers;  /* INPUT_MOD_*: what was held down at the time */
    uint8_t reserved[3];
    uint32_t ch;        /* the character typed, as a Unicode code point
                           (0: none -- a modifier, an arrow, a dead key) */
};

/* The driver fills in ascii and ch from a US layout. The display server
   translates again with the session's layout (lib/keymap.h) before a key
   reaches a window: there ch is the letter really typed (an o with a
   double acute on a Hungarian layout), and ascii is ch when it is ASCII.
   To get the letter as UTF-8: utf8_encode (lib/utf8.h), or
   gfx_key_utf8 (lib/gfx.h). */

/* Modifier keys are events too (ascii 0), and their state comes with
   every key, so a program never has to keep track of them itself. */
#define INPUT_MOD_SHIFT 0x01
#define INPUT_MOD_CTRL  0x02
#define INPUT_MOD_ALT   0x04
#define INPUT_MOD_SUPER 0x08    /* the GUI/"Windows" key (used for desktop
                                   shortcuts like Super-E) */
#define INPUT_MOD_ALTGR 0x10    /* the right Alt. On a layout with AltGr
                                   characters it chooses them, and the display
                                   server then takes INPUT_MOD_ALT away */
#define INPUT_MOD_CAPS  0x20    /* Caps Lock is on */

#define INPUT_BUTTON_LEFT   0x01
#define INPUT_BUTTON_RIGHT  0x02
#define INPUT_BUTTON_MIDDLE 0x04

struct input_mouse {
    int16_t dx;         /* movement since the last event: right is positive */
    int16_t dy;         /* down is positive (screen direction) */
    uint8_t buttons;    /* INPUT_BUTTON_* held down now */
    int8_t wheel;       /* wheel notches since the last event: positive is
                           towards the user (the page moves down); in what
                           was a padding byte, so older senders give 0 */
};

/* A driver -> inputd call (INPUT_LISTEN: the display server's). */
enum input_feed_kind {
    INPUT_FEED_KEY   = 1,
    INPUT_FEED_MOUSE = 2,
    INPUT_LISTEN     = 3,   /* send me the events from now on (kind only) */
};

struct input_feed {
    uint32_t kind;          /* INPUT_FEED_* */
    uint8_t scancode;       /* KEY: set 1, without the release bit */
    uint8_t extended;       /* KEY: 1 = E0-prefixed */
    uint8_t pressed;        /* KEY: 1 = pressed, 0 = released */
    uint8_t reserved;
    struct input_mouse mouse;   /* MOUSE */
};

#define INPUT_REPEAT_DELAY_MS 500
#define INPUT_REPEAT_MS       33    /* about 30 a second */
