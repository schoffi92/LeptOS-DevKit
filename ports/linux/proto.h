/*
 * proto.h: what the host (session.c) and the agent in the guest
 * (guest/init.c) say to each other, over a virtio port. Frames: this head,
 * then `size` bytes. Several sessions can go on at once, by number.
 */
#ifndef PROTO_H
#define PROTO_H

#include <stdint.h>

#define PROTO_VERSION 1
#define GUEST_FILES "/mnt/leptos"               /* where LeptOS's files are in the guest */
#define FILES_TAG   "leptos"                    /* what the device calls them */
#define FRAME_MAX  16384        /* bytes after a head */
#define WINDOW     131072       /* bytes on their way without a CREDIT, each direction of a session */

struct frame {
    uint16_t session;
    uint8_t type, version;
    uint32_t size;
};

enum {
    /* from the host */
    OPEN = 1,       /* struct open, then strings, each with its NUL: the folder,
                       "NAME=value" ..., an empty one, the words of the command
                       (none: the user's shell, as at a login) */
    IN,             /* typed, or from a file */
    IN_END,         /* there is no more */
    SIZE,           /* struct open: only its size counts */
    SIGNAL,         /* a byte: to the session's processes */
    HALT,           /* end everything, write the disk, stop */
    /* from the guest */
    HELLO = 32,     /* ready */
    OUT, ERR,       /* written */
    EXIT,           /* a byte: the command's exit status. The session is over */
    TROUBLE,        /* text: Linux cannot start */
    /* both */
    CREDIT = 64,    /* uint32_t: so many bytes have been passed on */
};

struct open { uint16_t columns, rows; uint8_t terminal, unused[3]; };

#endif
