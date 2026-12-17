/*
 * image.h - load images: /lib/libimage.so.
 *
 * One call for the formats LeptOS reads, told apart by their first bytes
 * (not by the file name):
 *
 *   PNG, JPEG, GIF (its first frame), BMP, TGA, PNM (PPM/PGM)  stb_image
 *   WebP (lossy or lossless; an animation's first frame)       libwebp.so
 *
 * Every image comes back as RGBA, 4 bytes a pixel, rows top to bottom with
 * no padding: what gfx_blit() draws (alpha blended over the window).
 *
 *   int err;
 *   struct image *img = image_load("/usr/share/icons/x.png", &err);
 *   if (!img) { printf("%s\n", image_strerror(err)); ... }
 *   gfx_blit(win, 10, 10, img->width, img->height, img->pixels, img->width, img->height);
 *   image_free(img);
 */
#ifndef IMAGE_H
#define IMAGE_H

#include <stddef.h>
#include <stdint.h>

/* The most pixels an image may have: 64 MiB of RGBA. Bigger ones are
   refused (IMAGE_ETOOBIG) before their pixels are allocated. */
#define IMAGE_MAX_PIXELS (16u * 1024 * 1024)

/* Errors (negative), for image_strerror(). */
#define IMAGE_EOPEN    (-1)             /* the file cannot be opened or read */
#define IMAGE_EFORMAT  (-2)             /* not a format image knows */
#define IMAGE_EDAMAGED (-3)             /* the format is known, the data is not right */
#define IMAGE_ETOOBIG  (-4)             /* more than IMAGE_MAX_PIXELS */
#define IMAGE_ENOMEM   (-5)

struct image {
    int width, height;
    uint8_t *pixels;                    /* RGBA, width * height * 4 bytes */
    const char *format;                 /* "PNG", "JPEG", "GIF", "BMP", "TGA", "PNM", "WebP" */
};

/* Load a file, or bytes in memory (not kept: they may go once it
   returns). NULL on failure, with the reason in *err (if err is not
   NULL). */
struct image *image_load(const char *path, int *err);
struct image *image_load_memory(const void *data, size_t len, int *err);

/* The size and format without decoding the pixels: 0, or an error. */
int image_info_memory(const void *data, size_t len, int *width, int *height, const char **format);

void image_free(struct image *img);

const char *image_strerror(int err);
const char *image_version(void);        /* "image 1.0 (stb_image 2.34, libwebp 1.6.0)" */

#endif
