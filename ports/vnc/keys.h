/*
 * keys.h - between VNC's keys and LeptOS's. VNC names a key by its keysym
 * (X11's number for the character or the key); LeptOS by its place on the
 * keyboard (a PC set-1 scancode), which types what the user's layout says.
 */
#pragma once
#include <stdint.h>

/* One press: a key, and what it wants held (KEY_SHIFT, KEY_ALTGR), or
   KEY_ANY: whatever is held stays (Enter, the arrows, Shift itself). */
#define KEY_SHIFT 1
#define KEY_ALTGR 2
#define KEY_ANY   (-1)
struct stroke {
    uint8_t scancode, extended;
    int8_t level;
};

/* The strokes that type keysym on a layout ("us", "uk", "de", "fr", "hu";
   another is taken as "us"): how many, 0 if no key does. Two: a dead key
   (an accent), then the letter or a space. */
int key_strokes(const char *layout, uint32_t keysym, struct stroke out[2]);

/* The keysym of a key that types no character (0: it has none), and the
   keysym of a character. */
uint32_t key_special(int scancode, int extended);
uint32_t key_of_char(uint32_t ch);
