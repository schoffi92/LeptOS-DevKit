#pragma once

#include <stdint.h>

/*
 * Game pads and joysticks.
 *
 * struct pad_raw is what a pad sends, as the driver reads it: its
 * buttons as bits (button 1 is bit 0), its axes scaled to -32768..32767
 * (a stick at rest near 0; a trigger, which HID gives as 0..max, runs
 * from -32768 released to 32767 pressed), and its hat switch (the D-pad
 * of many pads) as a direction. Which button is "A" and which axis is
 * the right stick differs from pad to pad: the standard layout (A, B, X,
 * Y, shoulders, sticks, triggers, D-pad) comes from a mapping (G4).
 */

#define PAD_RAW_BUTTONS 32
#define PAD_RAW_AXES    8

enum pad_hat {
    PAD_HAT_CENTERED = 0,
    PAD_HAT_UP = 1, PAD_HAT_RIGHT = 2, PAD_HAT_DOWN = 4, PAD_HAT_LEFT = 8,
    /* diagonals: UP | RIGHT and so on */
};

/* The standard buttons, for pads whose layout is known (Xbox, and HID pads
   with a mapping): A B X Y, the shoulders, Back (View) and Start (Menu),
   the sticks pressed, Guide (the Xbox / PS button), and Misc: Share on
   Xbox Series pads, the touchpad press on PlayStation ones. */
enum pad_button {
    PAD_A = 1u << 0, PAD_B = 1u << 1, PAD_X = 1u << 2, PAD_Y = 1u << 3,
    PAD_LB = 1u << 4, PAD_RB = 1u << 5, PAD_BACK = 1u << 6, PAD_START = 1u << 7,
    PAD_LSTICK = 1u << 8, PAD_RSTICK = 1u << 9, PAD_GUIDE = 1u << 10,
    PAD_MISC = 1u << 11,
};
/* and the standard axes: left X, left Y, right X, right Y (down positive),
   left trigger, right trigger */
enum { PAD_AXIS_LX, PAD_AXIS_LY, PAD_AXIS_RX, PAD_AXIS_RY, PAD_AXIS_LT, PAD_AXIS_RT };

struct pad_raw {
    uint32_t buttons;               /* bit n: button n + 1 held */
    int16_t axis[PAD_RAW_AXES];
    uint8_t hat;                    /* PAD_HAT_* bits */
    uint8_t nbuttons, naxes;        /* how many the pad has */
    uint8_t reserved;
};

/*
 * The pad service: inputd (registered as "input") keeps a table of the
 * pads plugged in. Drivers (xhcid) attach a pad, feed its state on every
 * change, and detach it; programs list the pads, read a pad's state, watch
 * them (a message on every change) and make a pad rumble.
 *
 * All are calls to "input"; a request starts with its op (uint32_t).
 *
 *   PAD_ATTACH, PAD_FEED, PAD_DETACH   drivers, root only
 *   PAD_LIST, PAD_STATE, PAD_WATCH,    root, and the user at the screen
 *   PAD_UNWATCH, PAD_RUMBLE,             (WIN_SESSION): RAT_EPERM else
 *   PAD_CONFIG, PAD_CONFIG_CLEAR,
 *   PAD_RAWSTATE
 *
 * The user's settings for a model of pad (by its USB ids: struct
 * pad_config) are kept by inputd and applied to every pad of that model,
 * before anyone reads it: each raw axis calibrated, then a mapping (a
 * padmap string, lib/padmap.h, over the raw state: it can make a HID pad
 * standard, or swap buttons on one that is), then the sticks' dead zones.
 * PAD_STATE and the events give that result; PAD_RAWSTATE what the driver
 * fed, for the settings panel to calibrate and map from. The desktop hands
 * the user's settings (~/.config/gamepads, lib/padcfg.h) over at login.
 *
 * A watcher gets a PAD_EVENT message (struct pad_event in data) when a
 * pad comes, goes, or changes. A full mailbox drops the event: a program
 * that must not miss a state reads it with PAD_STATE. A watcher that has
 * ended is forgotten. Rumble goes back to the pad's driver as a
 * PAD_MSG_RUMBLE message; inputd stops it after the time asked for.
 */

#define PADS_MAX 8
#define PAD_NAME_MAX 32

enum pad_op {
    PAD_ATTACH  = 0x101,    /* struct pad_attach -> struct pad_reply (id) */
    PAD_FEED    = 0x102,    /* struct pad_feed -> struct pad_reply */
    PAD_DETACH  = 0x103,    /* struct pad_request -> struct pad_reply */
    PAD_LIST    = 0x110,    /* struct pad_request -> struct pad_list */
    PAD_STATE   = 0x111,    /* struct pad_request (id) -> struct pad_state */
    PAD_WATCH   = 0x112,    /* struct pad_request -> struct pad_reply */
    PAD_UNWATCH = 0x113,    /* struct pad_request -> struct pad_reply */
    PAD_RUMBLE  = 0x114,    /* struct pad_rumble -> struct pad_reply */
    PAD_CONFIG  = 0x115,    /* struct pad_config -> struct pad_reply */
    PAD_CONFIG_CLEAR = 0x116,   /* struct pad_request -> struct pad_reply: all settings dropped */
    PAD_RAWSTATE = 0x117,   /* struct pad_request (id) -> struct pad_state, as fed */
};

enum pad_type {
    PAD_TYPE_HID = 1,       /* a HID pad or joystick: raw layout */
    PAD_TYPE_XBOX360 = 2,
    PAD_TYPE_XBOXONE = 3,   /* One and Series */
    PAD_TYPE_PS4 = 4,       /* DualShock 4: standard layout from a mapping */
    PAD_TYPE_PS5 = 5,       /* DualSense */
    PAD_TYPE_MAPPED = 6,    /* another HID pad that a mapping made standard */
};

#define PAD_F_STANDARD 0x01 /* buttons and axes in the standard layout */
#define PAD_F_RUMBLE   0x02 /* it can rumble */
#define PAD_F_HAT      0x04 /* it has a hat (D-pad) */

struct pad_info {
    uint8_t id;             /* 0..PADS_MAX-1 */
    uint8_t type;           /* PAD_TYPE_* */
    uint8_t flags;          /* PAD_F_* */
    uint8_t nbuttons, naxes;
    uint8_t reserved[3];
    uint16_t vendor, product;   /* USB ids */
    uint32_t serial;        /* a number of its own for each plug-in */
    char name[PAD_NAME_MAX];
};

struct pad_request {        /* LIST, STATE, DETACH, WATCH, UNWATCH */
    uint32_t op;
    uint32_t id;
};

struct pad_attach {
    uint32_t op;            /* PAD_ATTACH */
    uint32_t driver_slot;   /* the driver's own number for it (rumble) */
    struct pad_info info;   /* id and serial are filled in by inputd */
};

struct pad_feed {
    uint32_t op;            /* PAD_FEED */
    uint32_t id;
    struct pad_raw raw;
};

struct pad_rumble {
    uint32_t op;            /* PAD_RUMBLE */
    uint32_t id;
    uint16_t strong, weak;  /* the big (low) and small (high) motor: 0..65535 */
    uint32_t ms;            /* for how long (at most 10000); 0: stop */
};

struct pad_reply {
    int64_t status;         /* 0 (ATTACH: the id), or RAT_E* */
};

struct pad_list {
    int64_t status;
    uint32_t n, reserved;
    struct pad_info pad[PADS_MAX];
};

struct pad_state {
    int64_t status;         /* RAT_ENOENT: no pad with that id */
    uint32_t serial, reserved;
    struct pad_raw raw;
};

/* A calibration of one raw axis: where it rests and its two ends, as the
   driver reads them. An axis that rests at one end (a trigger) is
   stretched from min to max; one that rests in the middle, each side on
   its own. */
struct pad_cal {
    int16_t min, center, max;
    int16_t reserved;
};

#define PAD_MAP_MAX 384
#define PAD_DEADZONE_MAX 50         /* per cent */

struct pad_config {         /* PAD_CONFIG: for every pad with these ids */
    uint32_t op;
    uint16_t vendor, product;
    uint8_t deadzone[2];    /* left stick, right stick: per cent, 0..PAD_DEADZONE_MAX */
    uint8_t calibrated;     /* bit n: cal[n] is used */
    uint8_t reserved;
    struct pad_cal cal[PAD_RAW_AXES];
    char map[PAD_MAP_MAX];  /* a padmap string; "" keeps the pad's own layout */
};

/* Messages. */
#define PAD_EVENT      0x200    /* input -> watcher: struct pad_event */
#define PAD_MSG_RUMBLE 0x201    /* input -> driver: struct pad_rumble_msg */

enum pad_event_what { PAD_EV_STATE = 0, PAD_EV_ATTACHED = 1, PAD_EV_DETACHED = 2 };

struct pad_event {
    uint8_t id, what;       /* PAD_EV_* */
    uint8_t reserved[2];
    uint32_t serial;
    struct pad_raw raw;     /* the state now (DETACHED: all released) */
};

struct pad_rumble_msg {
    uint32_t driver_slot;
    uint16_t strong, weak;  /* 0 and 0: stop */
};
