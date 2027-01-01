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
 *
 * And one format written (image 1.1): PNG, with zlib (libz.so).
 */
#ifndef IMAGE_H
#define IMAGE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The most pixels an image may have: a 50-megapixel photo, 200 MB of RGBA.
   Bigger ones are refused (IMAGE_ETOOBIG) before their pixels are allocated. */
#define IMAGE_MAX_PIXELS 50000000u

/* Errors (negative), for image_strerror(). */
#define IMAGE_EOPEN    (-1)             /* the file cannot be opened or read */
#define IMAGE_EFORMAT  (-2)             /* not a format image knows */
#define IMAGE_EDAMAGED (-3)             /* the format is known, the data is not right */
#define IMAGE_ETOOBIG  (-4)             /* more than IMAGE_MAX_PIXELS */
#define IMAGE_ENOMEM   (-5)
#define IMAGE_EWRITE   (-6)             /* the file cannot be written (image 1.1) */
#define IMAGE_EINVAL   (-7)             /* a size of 0 or less, no pixels (image 1.1) */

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

/* Write RGBA pixels (4 bytes each, rows `stride` bytes apart; 0 means
   width * 4) as a PNG file (image 1.1). An image with no transparent pixel
   is written as RGB, a quarter smaller. Each row gets the PNG filter that
   suits it best, then zlib compresses. 0, or an error; a file that could
   not be finished is removed. */
int image_save_png(const char *path, int width, int height, const uint8_t *rgba, size_t stride);

const char *image_strerror(int err);
const char *image_version(void);        /* "image 1.1 (stb_image 2.34, libwebp 1.6.0, zlib 1.4)" */


#ifdef __cplusplus
}
#endif
#endif
