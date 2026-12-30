/*
 * clip.h - the system clipboard: client calls (clip.c, in libgfx.so) and
 * the protocol (docs/clipboard.md).
 *
 * clipd (a server registered as "clip", one per session) holds one item:
 *
 *   text     UTF-8, at most CLIP_TEXT_MAX bytes
 *   files    paths marked copy or cut: a reference, whoever pastes does the
 *            copying or moving; at most CLIP_FILES_MAX of them
 *   image    RGBA pixels, as image.h and gfx_blit have them
 *   sound    a WAV file's bytes
 *
 * What is too long is refused (RAT_ENOSPC), never cut short, and leaves
 * the item that was there. Each change gives the item a new serial number.
 * Only the session's user and root may use it (RAT_EPERM).
 *
 *   clip_set_text("hello", 5);
 *
 *   struct clip_data d;
 *   if (clip_open(&d, CLIP_KIND_IMAGE) == CLIP_KIND_IMAGE) {
 *       ... d.info.width, d.info.height, d.pixels ...
 *       clip_close(&d);
 *   }
 */
#ifndef CLIP_H
#define CLIP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CLIP_KIND_NONE  0
#define CLIP_KIND_COPY  1               /* files, to copy */
#define CLIP_KIND_CUT   2               /* files, to move */
#define CLIP_KIND_TEXT  3
#define CLIP_KIND_IMAGE 4
#define CLIP_KIND_SOUND 5
#define CLIP_KIND_FILES 100             /* clip_open: either of COPY and CUT */
#define CLIP_KIND_ANY   101             /* clip_open: whatever is there */

#define CLIP_PATH_MAX   256             /* one path with its NUL (FS_PATH_MAX) */
#define CLIP_TEXT_MAX   4096            /* bytes of text, without a NUL */
#define CLIP_FILES_MAX  256             /* paths in one item */
#define CLIP_LIST_MAX   (32 * 1024)     /* all paths together, NULs included */
#define CLIP_DATA_MAX   (32u << 20)     /* an image or a sound */
#define CLIP_SIDE_MAX   16384           /* an image's width or height */

/* What is on the clipboard. */
struct clip_info {
    int64_t status;                     /* 0, or RAT_E* (the protocol's) */
    uint32_t kind;                      /* CLIP_KIND_* */
    uint32_t count;                     /* files: how many */
    uint64_t size;                      /* bytes of data */
    uint64_t serial;                    /* another number after each change */
    uint32_t width, height;             /* an image's */
};

/* An item, read by clip_open. data is ours until clip_close, and has a NUL
   after it. */
struct clip_data {
    struct clip_info info;
    void *data;                         /* text; the paths, each with its NUL;
                                           a WAV file */
    uint8_t *pixels;                    /* an image: RGBA, rows of width * 4 */
};

/* Each returns 0 or a RAT_E* code: RAT_ENOENT when there is no clipboard
   (no session), RAT_EPERM another user's, RAT_ENOSPC too long or too big,
   RAT_EINVAL not what the kind says. */
int64_t clip_set_text(const char *s, size_t n);         /* n = 0 empties it */
int64_t clip_set_files(uint32_t kind, const char *paths, size_t size);
                                        /* absolute paths, a NUL after each */
int64_t clip_set_image(const uint8_t *rgba, uint32_t width, uint32_t height,
                       size_t stride);  /* stride 0: width * 4 */
int64_t clip_set_sound(const void *wav, size_t size);
int64_t clip_clear(uint64_t serial);    /* 0: whatever is there; else only that
                                           item (RAT_EAGAIN: a newer one is) */

int64_t clip_get_info(struct clip_info *info);

/* Read the item if it is of this kind (CLIP_KIND_*, or _FILES or _ANY):
   its kind, and the caller calls clip_close; or 0 (it is not, or the
   clipboard is empty) or a RAT_E* code, with nothing to close. */
int64_t clip_open(struct clip_data *d, uint32_t kind);
void clip_close(struct clip_data *d);

/* The path after p in an item of files, or NULL after the last; p = NULL
   gives the first. */
const char *clip_next_path(const struct clip_data *d, const char *p);

/* The text, with a NUL, as much as fits in out (whole characters): its
   length, or -1 when the clipboard holds no text. */
int64_t clip_get_text(char *out, size_t sz);

/* ---- the protocol ------------------------------------------------------- */

/* The first two are from when the clipboard held one string of 255 bytes;
   programs built then still make them. CLIP_GET answers them with an item
   that fits (a short text, one path) and otherwise says it is empty. */
#define CLIP_SET   1                    /* struct clip_request -> int64_t */
#define CLIP_GET   2                    /* struct clip_request -> clip_reply */
/* These take a struct clip_call and answer with a struct clip_info. The
   data is in shared memory the caller made and granted to clipd. */
#define CLIP_INFO  3
#define CLIP_PUT   4                    /* kind, size, shm (clipd reads it) */
#define CLIP_FETCH 5                    /* serial, size, shm (clipd writes it);
                                           RAT_EAGAIN: the item has changed */
#define CLIP_CLEAR 6                    /* serial, or 0 */

struct clip_request {
    uint32_t op, kind;
    char path[CLIP_PATH_MAX];
};
struct clip_reply {
    int64_t kind;
    char path[CLIP_PATH_MAX];
};
struct clip_call {
    uint32_t op, kind;
    uint64_t size, shm, serial;
};

/* An image's data: this, then width * height * 4 bytes of RGBA. */
struct clip_image {
    uint32_t width, height, reserved[2];
};

#endif /* CLIP_H */

#ifdef __cplusplus
}
#endif
