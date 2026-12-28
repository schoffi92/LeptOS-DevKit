/*
 * sys.h - what the VNC programs ask LeptOS's servers for, without libgfx:
 * the screen's picture and pointer (the display server), key and button
 * presses (inputd) and the clipboard (clipd). A daemon has no window, so
 * libgfx's functions, which want one, are not for it.
 *
 * All return 0 (or what they say), or a negative RAT_E* code.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <rat/abi.h>

int64_t sys_lookup(const char *name);
/* A call to the service `name`: the reply's length. */
int64_t sys_ask(const char *name, const void *request, size_t request_len, void *reply,
                size_t reply_len);
int64_t sys_getpid(void);
int64_t sys_send(int64_t pid, const struct rat_message *m);
int sys_random(void *buffer, size_t len);

/* The screen. shot_update copies it into pixels (XRGB, width a line, no
   padding), making the buffer anew when the size changes; RAT_EBUSY while
   the password prompt is up. Pixels stay valid until the next update. */
struct shot {
    uint32_t *pixels;
    int width, height;
    uint64_t shm_id, shm_size;
};
int shot_update(struct shot *s);
void shot_free(struct shot *s);

/* Input, as if from a keyboard and mouse. Root only. */
int feed_key(int scancode, int extended, int pressed);
int feed_buttons(int buttons, int wheel);       /* INPUT_BUTTON_* */
int feed_pointer(int x, int y, int width, int height);

/* Who is at the screen: 1 and the user's id, or 0 at the login screen. */
int session_user(uint32_t *uid);

/* The clipboard: text of at most CLIP_MAX bytes, UTF-8. */
#define CLIP_MAX 255
int clip_get(char text[CLIP_MAX + 1]);          /* its length */
int clip_set(const char *text, size_t len);     /* cut to CLIP_MAX bytes */
/* The longest start of text of at most max bytes that ends between two
   characters. */
size_t utf8_cut(const char *text, size_t len, size_t max);
