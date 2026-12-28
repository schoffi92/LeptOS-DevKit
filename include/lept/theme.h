#pragma once

/*
 * Read a theme file (see <rat/theme.h>): its names, colours, drawing numbers
 * and icons. Free of malloc and the C library, so native programs, POSIX
 * programs and the display server can all link it: a struct theme carries
 * its own memory, icons included, so keep one in static storage.
 *
 *     static struct theme t;
 *     theme_open(&t, "retro");             // or the built-in Light on failure
 *     uint32_t bg = theme_color(&t, THEME_C_WINDOW);
 *     const struct theme_image *im = theme_icon(&t, THEME_I_FOLDER, 16);
 *     if (im) gfx_blit(&win, x, y, 16, 16, im->rgba, im->width, im->height);
 */

#include <stddef.h>
#include <stdint.h>
#include <rat/theme.h>

#ifdef __cplusplus
extern "C" {
#endif

#define THEME_MAX_ICONS 96              /* directory entries kept */
#define THEME_POOL      (256 * 1024)    /* bytes for icon pixels */
#define THEME_ICON_MAX  256             /* the largest icon side read */

struct theme_image {
    int width, height;
    const uint8_t *rgba;                /* R, G, B, A; rows top to bottom */
};

struct theme {
    char codename[THEME_CODENAME_MAX];
    char name[THEME_NAME_MAX];
    char version[THEME_VERSION_MAX];
    char path[64];                      /* "" for the built-in theme */
    uint32_t colors[THEME_C_COUNT];
    int32_t metrics[THEME_M_COUNT];
    int nicons;
    struct theme_icon_entry dir[THEME_MAX_ICONS];
    struct theme_image img[THEME_MAX_ICONS];    /* rgba NULL until read */
    signed char failed[THEME_MAX_ICONS];        /* could not be read */
    size_t pool_used;
    uint8_t pool[THEME_POOL];
};

/* The built-in look ("light"): the colours and numbers every theme falls
   back to, and no icons. */
void theme_builtin(struct theme *t);

/* Open THEME_DIR/<codename>.theme. Returns 0, or a negative RAT_E* code --
   and then *t is the built-in theme, ready to use either way. */
int theme_open(struct theme *t, const char *codename);

/* Call fn for each theme in THEME_DIR, by codename (unsorted). Returns how
   many there were, or a negative RAT_E* if the folder cannot be read. */
int theme_list(void (*fn)(const char *codename, void *arg), void *arg);

/* A codename is 1..31 of [a-z0-9_-]: the one check that keeps theme_open
   inside THEME_DIR. */
int theme_codename_ok(const char *codename);

static inline const char *theme_codename(const struct theme *t) { return t->codename; }
static inline const char *theme_name(const struct theme *t) { return t->name; }
static inline const char *theme_version(const struct theme *t) { return t->version; }

/* 0x00RRGGBB, or the built-in colour for an id the theme does not set. */
uint32_t theme_color(const struct theme *t, int id);

/* A drawing number (THEME_M_*), or the built-in one. */
int theme_metric(const struct theme *t, int id);

/* An icon at about `size` pixels: the theme's nearest size (a larger one on
   a tie), read on first use. A missing icon falls back -- folder_open to
   folder, pdf/image/archive/executable to file, trash_full to trash -- and
   NULL means there is none: draw something else. The image may not be
   `size` square; draw it scaled (gfx_blit scales). */
const struct theme_image *theme_icon(struct theme *t, int id, int size);

/* The THEME_I_* whose key (the second column of THEME_ICONS) is `name`,
   such as "folder" or the app icon "appman"; -1 if none. */
int theme_icon_id(const char *name);

/* The icon for a directory entry: THEME_I_FOLDER (".." FOLDER_OPEN, "trash"
   TRASH), or for a file one by its extension (PDF, IMAGE, ARCHIVE), else
   EXECUTABLE if `exec`, else FILE. Returns the THEME_I_* chosen. */
int theme_file_icon_id(const char *name, int dir, int exec);

static inline const struct theme_image *theme_file_icon(struct theme *t, const char *name,
                                                        int dir, int exec, int size)
{
    return theme_icon(t, theme_file_icon_id(name, dir, exec), size);
}

#ifdef __cplusplus
}
#endif
