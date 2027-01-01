#pragma once

#include <stdint.h>
#include "input.h"

/*
 * The window protocol, between programs and the display server
 * (registered as "display"). Programs normally use libgfx (lib/gfx.h)
 * instead of this directly.
 *
 * A window's pixels belong to the program: it creates a shared memory
 * object of width * height * 4 bytes (XRGB, one line after the other),
 * grants it read-only to the display server, and passes its id in
 * WIN_CREATE. It draws into its own memory and tells the server what
 * changed with WIN_MSG_DAMAGE; the server copies just that part.
 *
 * Creating a window is a call (it needs an answer). Everything else is a
 * mailbox message, so neither side ever waits for the other: damage and
 * destroy from the program, events from the server.
 */

#define WINDOW_TITLE_MAX 32
#define WINDOW_MIN_SIZE  16
#define WINDOW_ANYWHERE  (-1)
#define WIN_STRIP_HEIGHT 22     /* the strip across the top: no window covers it */

/* --- call: program -> display ------------------------------------------- */

#define WIN_CREATE 1

/* Window styles. NORMAL: a titled, movable, stacking window (the default,
   value 0, so a zero-filled request asks for it). DESKTOP: a borderless
   window pinned to the back, under every normal window and never raised
   above them -- the surface a desktop or a wallpaper draws on. The server
   forces its size and position to the whole area below the strip (ask
   WIN_SCREEN for that size first). PLAIN: a borderless window that still
   stacks and raises like a normal one -- for a transient overlay such as a
   right-click menu or a tooltip. It is placed where asked, dismiss it (close
   its window) when it loses focus. */
#define WIN_STYLE_NORMAL  0
#define WIN_STYLE_DESKTOP 1
#define WIN_STYLE_PLAIN   2
/* DIALOG: a titled, movable window like NORMAL, but fixed-size -- its title
   bar carries only a close box (no minimise or maximise). For message boxes,
   pickers and other transient fixed dialogs. */
#define WIN_STYLE_DIALOG  3
/* TOAST: a borderless window like PLAIN, for a notification. It floats
   above every other window, never takes the keyboard focus (a click still
   reaches it), is not switched to by Alt-Tab nor hidden by Super-D, and is
   not drawn while the screen is locked. */
#define WIN_STYLE_TOAST   4
/* An option ORed into a NORMAL window's style: the window can change size.
   Its title bar then has a maximise button, and the program must answer
   WIN_EVENT_RESIZE with WIN_MSG_RESIZE (libgfx does: gfx_open_resizable).
   WIN_STYLE_KIND takes the option off again. */
#define WIN_STYLE_RESIZABLE 0x100
/* An option ORed into a DIALOG's style: the program that started this one
   waits for it (a message box, a file dialog). While the dialog is up, that
   program's windows stay behind it, and a click on them brings the dialog to
   the front instead of reaching them. A program without a window of its own
   (an editor in a terminal) stands for the nearest one above it that has
   one. Only for a parent of the same user. */
#define WIN_STYLE_MODAL 0x200
#define WIN_STYLE_KIND(style) ((style) & 0xFF)

struct win_create_request {
    uint32_t op;                    /* WIN_CREATE */
    int32_t width, height;          /* of the content, without decorations */
    int32_t x, y;                   /* wished position of the content, or
                                       WINDOW_ANYWHERE: the server decides */
    uint32_t style;                 /* WIN_STYLE_* */
    uint64_t shm_id;                /* the pixels: >= width * height * 4 bytes */
    char title[WINDOW_TITLE_MAX];
};

struct win_create_reply {
    int64_t status;                 /* 0, or a negative RAT_E* code */
    uint32_t window;                /* the window's number, in all messages */
    int32_t x, y;                   /* where the server placed the content, on screen */
};

/* WIN_SCREEN: ask the server for the usable desktop area (the screen minus
   the top strip). A desktop window should be exactly this big. */
#define WIN_SCREEN 3

struct win_screen_request {
    uint32_t op;                    /* WIN_SCREEN */
};

struct win_screen_reply {
    int64_t status;                 /* 0, or a negative RAT_E* code */
    int32_t width, height;          /* the area a desktop window should fill */
};

/*
 * WIN_MODES: the screen modes the display can switch to, and the one it is
 * in (the whole screen, strip included). A display without a driver for
 * its card has one mode: the one GRUB set.
 *
 * WIN_SET_MODE: switch to one of them. Only the session's own user (the
 * desktop window's owner) or root may. Then every window gets
 * WIN_EVENT_SCREEN; the desktop window, maximised windows and plain windows
 * that filled the old area get WIN_EVENT_RESIZE for their new size; other
 * windows are moved back on screen if they fell off it.
 */
#define WIN_MODES     9
#define WIN_SET_MODE 10
#define WIN_MODES_MAX 32

struct win_mode {
    uint16_t width, height;
};

struct win_modes_request {
    uint32_t op;                    /* WIN_MODES */
};
struct win_modes_reply {
    int64_t status;                 /* 0, or a negative RAT_E* code */
    int32_t width, height;          /* the mode it is in */
    uint32_t count;                 /* mode[0..count) */
    uint32_t reserved;
    struct win_mode mode[WIN_MODES_MAX];    /* smallest first */
};

struct win_set_mode_request {
    uint32_t op;                    /* WIN_SET_MODE */
    int32_t width, height;
};
struct win_set_mode_reply {
    int64_t status;                 /* 0; RAT_EPERM: not the session's user;
                                       RAT_EINVAL: not a mode it can set (the
                                       old one stays) */
    int32_t width, height;          /* the mode it is in now */
};

/* WIN_POINTER: put the pointer at an absolute place, as a fraction of the
   screen (0..WIN_POINTER_RANGE on each axis): VirtualBox's mouse
   integration (vmmdevd), where the host says where its mouse is over the
   VM's window. Buttons still come from the mouse. Root only.
   While a window has captured the pointer (WIN_CAPTURE) the place is not
   taken, and the reply says so: vmmdevd then turns absolute positions off,
   so VirtualBox sends plain mouse movements, until a query (x and y both
   WIN_POINTER_QUERY: nothing moves) says the capture is over. */
#define WIN_POINTER 11
#define WIN_POINTER_RANGE 0xFFFF
#define WIN_POINTER_QUERY 0xFFFFFFFFu

struct win_pointer_request {
    uint32_t op;                    /* WIN_POINTER */
    uint32_t x, y;                  /* 0..WIN_POINTER_RANGE, or both WIN_POINTER_QUERY */
};
struct win_pointer_reply {
    int64_t status;                 /* 0, or RAT_EPERM */
    uint32_t captured;              /* 1: a window holds the pointer (relative) */
    uint32_t reserved;
};

/*
 * WIN_CAPTURE: what the pointer does over one of your windows (a game).
 *
 * WIN_CAPTURE_HIDE: the pointer is not drawn while it is over the window's
 * content. WIN_CAPTURE_RELATIVE: the window holds the pointer: it stays
 * where it is, hidden, and every movement of the mouse comes to the window
 * as a WIN_MOUSE_MOVE with dx, dy (x, y stay put); the buttons and the
 * wheel come to it wherever the pointer is. Mouse look in a game. Only a
 * focused window may hold it (RAT_EBUSY otherwise, and while the screen is
 * locked or the password prompt is up). The server lets go when the
 * window loses the focus (a click elsewhere is impossible, but Alt-Tab is
 * not), is minimised or goes, the screen locks, the prompt comes up, or a
 * Super key is pressed: the user's way out. It then sends
 * WIN_EVENT_CAPTURE with captured 0; asking again takes it back. mode 0:
 * neither.
 */
#define WIN_CAPTURE 15
#define WIN_CAPTURE_HIDE     1
#define WIN_CAPTURE_RELATIVE 2

struct win_capture_request {
    uint32_t op;                    /* WIN_CAPTURE */
    uint32_t window;                /* which of the caller's windows */
    uint32_t mode;                  /* WIN_CAPTURE_* bits */
};
struct win_capture_reply {
    int64_t status;                 /* 0; RAT_EINVAL: not your window;
                                       RAT_EBUSY: RELATIVE refused */
};

/*
 * WIN_WARP: put the pointer at (x, y) in one of your windows, the focused
 * one (window coordinates, kept inside it). The window gets a
 * WIN_MOUSE_MOVE for the new place. Ignored while the pointer is captured
 * (it does not move then). RAT_EBUSY: the window is not focused.
 */
#define WIN_WARP 16

struct win_warp_request {
    uint32_t op;                    /* WIN_WARP */
    uint32_t window;
    int32_t x, y;
};
struct win_warp_reply {
    int64_t status;                 /* 0, RAT_EINVAL, or RAT_EBUSY */
};

/* WIN_TITLE: another title for one of your windows. */
#define WIN_TITLE 17

struct win_title_request {
    uint32_t op;                    /* WIN_TITLE */
    uint32_t window;
    char title[WINDOW_TITLE_MAX];
};
struct win_title_reply {
    int64_t status;                 /* 0, or RAT_EINVAL */
};

/*
 * WIN_SHOT: a copy of what is on the screen, for screenshots. What: the
 * whole screen (WIN_SHOT_SCREEN), or the focused window with its frame
 * (WIN_SHOT_ACTIVE; the whole screen when no window has the focus). The
 * pointer is left out.
 *
 * With shm_id 0 the server only replies with where and how big the picture
 * is. Then the caller makes a shared memory object of at least
 * width * height * 4 bytes, grants it to the server writable (the server
 * maps it with RAT_SHM_WRITABLE, so a read-only grant gets RAT_EPERM), and
 * asks again with its id: the server copies the pixels in, XRGB
 * (0x00RRGGBB), rows top to bottom with no padding, and replies with the
 * size it copied (it may have changed in between: RAT_EINVAL if the buffer
 * is too small for it now). libgfx does all this: gfx_screenshot().
 *
 * Only the session's user (the owner of the desktop window) or root may,
 * and nobody while the password prompt is up (RAT_EBUSY).
 */
#define WIN_SHOT 12
#define WIN_SHOT_SCREEN 0
#define WIN_SHOT_ACTIVE 1

struct win_shot_request {
    uint32_t op;                    /* WIN_SHOT */
    uint32_t what;                  /* WIN_SHOT_SCREEN or WIN_SHOT_ACTIVE */
    uint64_t shm_id;                /* where to copy the pixels, or 0: the size only */
};
struct win_shot_reply {
    int64_t status;                 /* 0, or a negative RAT_E* code */
    int32_t x, y;                   /* where the picture is on the screen */
    int32_t width, height;
};

/*
 * WIN_LIST: the windows there are, the frontmost first, for debugging and
 * tests (the wndls command). It only tells; there is no way to change another
 * program's window. As titles may be private, it is for the session's user
 * and root (RAT_EPERM), and for nobody while the password prompt is up or the
 * screen is locked (RAT_EBUSY). The password prompt is not a window: it is
 * never in the list.
 */
#define WIN_LIST 18
#define WIN_LIST_MAX 32

#define WIN_LIST_FOCUSED   1
#define WIN_LIST_MINIMISED 2
#define WIN_LIST_HIDDEN    4        /* by "show the desktop" (Super+D) */
#define WIN_LIST_MAXIMISED 8
#define WIN_LIST_DIALOG    16
#define WIN_LIST_DESKTOP   32       /* the desktop itself */
#define WIN_LIST_TOAST     64       /* a notification */

struct win_list_entry {
    uint64_t pid;                   /* the program's, and its user */
    uint32_t uid;
    uint32_t id;                    /* the window's number */
    uint32_t flags;                 /* WIN_LIST_* bits */
    int32_t x, y, width, height;    /* all of it, with its frame */
    int32_t content_x, content_y;   /* what the program draws in */
    int32_t content_width, content_height;
    char title[WINDOW_TITLE_MAX];
    uint32_t reserved;
};
struct win_list_request {
    uint32_t op;                    /* WIN_LIST */
};
struct win_list_reply {
    int64_t status;                 /* 0, RAT_EPERM or RAT_EBUSY */
    uint32_t count;                 /* window[0..count) */
    uint32_t reserved;
    struct win_list_entry window[WIN_LIST_MAX];
};

/*
 * WIN_IDLE: how long since the last key or mouse movement, in milliseconds.
 * The desktop asks every few seconds and locks the screen when the user has
 * been away longer than they chose (the Display settings). The session's
 * user and root only (RAT_EPERM).
 */
#define WIN_IDLE 13

struct win_idle_request {
    uint32_t op;                    /* WIN_IDLE */
};
struct win_idle_reply {
    int64_t status;                 /* 0, or RAT_EPERM */
    uint64_t idle_ms;
};

/*
 * WIN_SESSION: who is at the screen -- the user and group of the session
 * whose desktop is up, or WIN_NO_SESSION for both at the login screen.
 * Anyone may ask. USB sticks are theirs (fatfs: owner "session"), and
 * they may eject them (usbstor).
 */
#define WIN_SESSION 14
#define WIN_NO_SESSION 0xFFFFFFFFu

struct win_session_request {
    uint32_t op;                    /* WIN_SESSION */
};
struct win_session_reply {
    int64_t status;                 /* 0 */
    uint32_t uid, gid;              /* WIN_NO_SESSION: nobody is logged in */
};

/* WIN_FOCUS: ask the server to give one of your windows the keyboard focus
   (and raise it to the front). A window the server has just made is not
   focused until it is clicked, so a dialog that must be typed into -- a Save
   dialog, say -- asks for focus as soon as it opens. The server grants it
   only for a window the caller owns. */
#define WIN_FOCUS 4

struct win_focus_request {
    uint32_t op;                    /* WIN_FOCUS */
    uint32_t window;                /* which of the caller's windows */
};
struct win_focus_reply {
    int64_t status;                 /* 0, or a negative RAT_E* code */
};

/*
 * WIN_GRAB: take (grab=1) or release (grab=0) exclusive input -- a screen lock.
 * While a window holds the grab the server keeps it focused and on top, sends
 * every key and mouse event to it alone, and ignores Alt-Tab and clicks aimed
 * at other windows, which are not drawn either. Only root may grab (the login
 * greeter, for the login and the lock screen); the grab also ends if the
 * window closes.
 */
#define WIN_GRAB 5

struct win_grab_request {
    uint32_t op;                    /* WIN_GRAB */
    uint32_t window;                /* which of the caller's windows */
    uint32_t grab;                  /* 1 = take the grab, 0 = release it */
};
struct win_grab_reply {
    int64_t status;                 /* 0, or a negative RAT_E* code */
};

/*
 * WIN_LOGIN: whose session starts now. Only that user (and root) may open the
 * desktop window, which makes its owner the session's user: who may copy the
 * screen, change its mode, and so on. Root only: the greeter says so at each
 * login, and WIN_NO_SESSION (nobody) while it shows the login screen.
 */
#define WIN_LOGIN 19

struct win_login_request {
    uint32_t op;                    /* WIN_LOGIN */
    uint32_t uid;                   /* the user, or WIN_NO_SESSION */
};
struct win_login_reply {
    int64_t status;                 /* 0, or a negative RAT_E* code */
};

/*
 * WIN_TRAY: put a short text item at the right end of the strip, or take it
 * away (an empty text). The strip stays the server's: it draws the items
 * itself, in its own font and colours, and hides them while the password
 * prompt is up, so no item can dress the strip up as the prompt. Only the
 * session's user may set items (the owner of the desktop window); a slot
 * belongs to the process that set it until that process takes it away or
 * ends. Slot 0 is the rightmost. A click on an item goes to its owner as
 * WIN_EVENT_TRAY (a message to the process: it needs no window).
 */
/*
 * The session's input settings: the keyboard layout and the mouse. The
 * desktop sends them at login from ~/.config/input, and the Input settings
 * dialog when the user saves. Only the session's own user (or root) may;
 * when the session ends (the desktop window goes) the defaults come back.
 */
#define WIN_INPUT 8
#define WIN_INPUT_LAYOUT_MAX 8      /* = KEYMAP_NAME_MAX: "hu", with the NUL */
#define WIN_MOUSE_SPEED_MIN 1
#define WIN_MOUSE_SPEED_MAX 10
#define WIN_MOUSE_SPEED_DEFAULT 5   /* the pointer moves as the mouse reports */

struct win_input_request {
    uint32_t op;                    /* WIN_INPUT */
    char layout[WIN_INPUT_LAYOUT_MAX]; /* a keymap name (lib/keymap.h) */
    int32_t mouse_speed;            /* WIN_MOUSE_SPEED_MIN..MAX */
    int32_t left_handed;            /* 1: the right button is the primary one */
};
struct win_input_reply {
    int64_t status;                 /* 0, RAT_EPERM (not the session's user),
                                       RAT_EINVAL (no such layout) */
};

#define WIN_TRAY 7
#define WIN_TRAY_SLOTS 4
#define WIN_TRAY_TEXT  24

struct win_tray_request {
    uint32_t op;                    /* WIN_TRAY */
    uint32_t slot;                  /* 0 .. WIN_TRAY_SLOTS-1 */
    char text[WIN_TRAY_TEXT];       /* "" = remove the item */
};
struct win_tray_reply {
    int64_t status;                 /* 0, RAT_EPERM (not the session's user),
                                       RAT_EEXIST (another process holds
                                       that slot) */
};

/*
 * The trusted password prompt. Only root may ask for it (the sudo service);
 * the display server checks the caller's uid, which the kernel reports.
 * The server draws the dialog itself, on top of everything, and while it
 * is shown every key goes to it and to nothing else. The strip at the top
 * of the screen, which no window may cover, turns red meanwhile: a program
 * can draw something that looks like the dialog in its own window, but it
 * cannot make the strip red. The answer comes when the user presses Enter
 * (the typed text) or Escape (RAT_ENOENT).
 */
#define WIN_PROMPT 2
#define WIN_PROMPT_LINES 4       /* the last may be empty: then the prompt is less high */
#define WIN_PROMPT_LINE  48
#define WIN_PROMPT_INPUT 64

struct win_prompt_request {
    uint32_t op;                    /* WIN_PROMPT */
    char title[WIN_PROMPT_LINE];    /* e.g. "Password for rat" */
    char lines[WIN_PROMPT_LINES][WIN_PROMPT_LINE];  /* what it is for */
};

struct win_prompt_reply {
    int64_t status;                 /* 0; RAT_ENOENT: cancelled; RAT_EPERM:
                                       not root; RAT_EFULL: another prompt
                                       is being shown */
    char input[WIN_PROMPT_INPUT];   /* what was typed, 0-terminated */
};

/* --- messages: program -> display --------------------------------------- */

#define WIN_MSG_DAMAGE  0x100       /* data: struct win_damage */
#define WIN_MSG_DESTROY 0x101       /* data: uint32_t window */
#define WIN_MSG_RESTORE 0x103       /* data: struct win_restore -- from the desktop:
                                       bring a minimised window back */
#define WIN_MSG_RESIZE  0x102       /* data: struct win_resize -- the answer to
                                       WIN_EVENT_RESIZE: the window's new pixels */

/* Only the desktop window's program may send it (its icon was clicked). */
struct win_restore {
    uint32_t window;                /* the minimised window */
};

/* The program has a new buffer of width * height * 4 bytes, granted to the
   server like the first one, already holding a picture. The server shows it
   in place of the old one at the place it chose for that size. */
struct win_resize {
    uint32_t window;
    int32_t width, height;
    uint32_t reserved;
    uint64_t shm_id;
};

struct win_damage {
    uint32_t window;
    int16_t x, y, w, h;             /* in window coordinates */
};

/* --- messages: display -> program (sender: the display server) ---------- */

#define WIN_EVENT_KEY    0x200      /* data: struct win_key_event */
#define WIN_EVENT_MOUSE  0x201      /* data: struct win_mouse_event */
#define WIN_EVENT_CLOSE  0x202      /* data: uint32_t window (the close box was clicked) */
#define WIN_EVENT_FOCUS  0x203      /* data: struct win_focus_event */
#define WIN_EVENT_HOTKEY 0x204      /* data: struct win_hotkey_event -- a global
                                       desktop shortcut the server caught, sent to
                                       the desktop window so it can act on it */

#define WIN_EVENT_TRAY   0x205      /* data: struct win_tray_event -- sent to
                                       the process that owns the clicked item */
#define WIN_EVENT_MOVED  0x206      /* data: struct win_moved_event -- the user
                                       dragged the window to a new place.
                                       libgfx takes it in (updates the window's
                                       x, y); programs do not see it */

#define WIN_EVENT_LOOK   0x207      /* data: struct win_look_event -- the
                                       session's look changed (the desktop
                                       sent WIN_APPEARANCE): sent to every
                                       window but the desktop, so a running
                                       program can redraw in the new theme */

#define WIN_LOOK_THEME_MAX 32       /* = APPEARANCE_THEME_NAME_MAX, with the NUL */

#define WIN_EVENT_RESIZE 0x208      /* data: struct win_resize_event -- the user
                                       maximised or restored the window: give it
                                       pixels of this size (WIN_MSG_RESIZE) */
struct win_resize_event {
    uint32_t window;
    int32_t width, height;
};

#define WIN_EVENT_MINIMISED 0x209   /* data: struct win_minimised_event -- to the
                                       desktop window only: a window was minimised
                                       (show an icon for it) or is back or gone
                                       (take the icon away) */
#define WIN_EVENT_CAPTURE 0x20B     /* data: struct win_capture_event -- the
                                       server let go of the pointer the window
                                       held (WIN_CAPTURE_RELATIVE) */
struct win_capture_event {
    uint32_t window;
    uint32_t captured;              /* 0: let go */
};

#define WIN_EVENT_SCREEN 0x20A      /* data: struct win_screen_event -- the
                                       screen mode changed (WIN_SET_MODE): sent
                                       to every window */
struct win_screen_event {
    uint32_t window;
    int32_t width, height;          /* the new usable area, as WIN_SCREEN says */
};

struct win_minimised_event {
    uint32_t window;                /* the desktop window it is sent to */
    uint32_t target;                /* the minimised window: WIN_MSG_RESTORE it */
    uint32_t minimised;             /* 1: show its icon; 0: remove it */
    char title[WINDOW_TITLE_MAX];   /* the icon's label */
};

struct win_look_event {
    uint32_t window;
    char theme[WIN_LOOK_THEME_MAX]; /* the theme's codename */
};

/* Where a window's content now starts on the screen, after a drag. A program
   needs it to open a popup (a menu) next to its own window. */
struct win_moved_event {
    uint32_t window;
    int16_t x, y;
};

/* A click on a tray item. x and w give where the item is on screen now, so
   its owner can open a popup right under it. */
struct win_tray_event {
    uint32_t slot;
    int16_t x, w;                   /* the item's left edge and width, in pixels */
    uint8_t buttons;                /* INPUT_BUTTON_* just pressed */
};

struct win_key_event {
    uint32_t window;
    struct input_key key;
};

enum win_mouse_kind { WIN_MOUSE_MOVE, WIN_MOUSE_PRESS, WIN_MOUSE_RELEASE, WIN_MOUSE_WHEEL };

struct win_mouse_event {
    uint32_t window;
    int16_t x, y;                   /* in window coordinates */
    uint8_t buttons;                /* INPUT_BUTTON_* held now */
    uint8_t kind;                   /* enum win_mouse_kind */
    int8_t wheel;                   /* WIN_MOUSE_WHEEL: notches, positive
                                       towards the user (scroll down); sent
                                       to the window under the pointer */
    uint8_t captured;               /* 1: the window holds the pointer */
    int16_t dx, dy;                 /* WIN_MOUSE_MOVE: how far the mouse moved
                                       (the pointer, or while captured the
                                       mouse alone) */
    uint32_t ms;                    /* when: sys_clock in milliseconds, its low
                                       32 bits (gfx_event_ms; 0: not said) */
};

struct win_focus_event {
    uint32_t window;
    uint8_t focused;
};

/* A global shortcut the server caught and forwarded to the desktop window. */
#define WIN_HOTKEY_FILES 1          /* Super-E: open the file browser */
#define WIN_HOTKEY_SHOT_SCREEN 2    /* PrtSc: a screenshot of the whole screen */
#define WIN_HOTKEY_SHOT_WINDOW 3    /* Alt+PrtSc: ... of the active window */
#define WIN_HOTKEY_SHOT_ASK    4    /* Shift+PrtSc: ... of the screen, asking where to save it */
#define WIN_HOTKEY_LOCK        5    /* Super+L: lock the screen */
#define WIN_HOTKEY_SETTINGS    6    /* Super+I: open Settings */
#define WIN_HOTKEY_GAMES       7    /* Super+G: the game being played, or the couch view */
#define WIN_HOTKEY_COPY_SCREEN 8    /* Ctrl+PrtSc: the screen, onto the clipboard */
#define WIN_HOTKEY_COPY_WINDOW 9    /* Ctrl+Alt+PrtSc: the active window, likewise */
#define WIN_HOTKEY_MENU       10    /* a click on the system's name in the strip: the desktop's menu */

struct win_hotkey_event {
    uint32_t window;
    uint32_t id;                    /* WIN_HOTKEY_* */
};
