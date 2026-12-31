/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * links.h - for board.c: what a MIDI message does to what is linked to it
 * (board.h, sacl_board_link).
 */
#ifndef SACL_LINKS_H
#define SACL_LINKS_H

#include "board.h"
#include "json.h"

struct link_turn {
    int was;                    /* kept between messages: it was down */
    int down, pressed, key;     /* now; just now; it is a key */
    float part;
};

int link_same(const struct sacl_link *, const struct sacl_link *);
/* p 0: the pedal's switch. 0, or why it cannot be. */
const char *link_wrong(const struct sacl_link *, const struct sacl_param *);
/* Is the message this link's? */
int link_takes(const struct sacl_link *, const uint8_t *message, int size, struct link_turn *);
/* Is the pedal on then? */
int link_switch(const struct sacl_link *, const struct link_turn *, int on);
/* 1: the setting, which is `now`, becomes *to. */
int link_value(const struct sacl_link *, const struct link_turn *, const struct sacl_param *, float now, float *to);

int link_read(const struct json *, struct sacl_link *);         /* 0: it is no link */
struct json *link_json(const struct sacl_link *, struct json *(*number)(float), int *bad);

#endif
