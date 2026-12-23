/*
 * audiodec.h - decode sound files: /lib/libaudiodec.so.
 *
 * One interface for the formats LeptOS plays, told apart by their first
 * bytes (not by the file name):
 *
 *   WAV         PCM, 8, 16, 24 or 32-bit integer, or 32-bit float
 *   MP3         MPEG-1/2 layer III (dr_mp3)
 *   FLAC        plain .flac, or FLAC in an Ogg stream (dr_flac)
 *   Ogg Vorbis  .ogg (libvorbisfile.so)
 *
 *   struct audiodec *d = audiodec_open("/usr/share/sounds/x.ogg", &err);
 *   if (!d) { printf("%s\n", audiodec_strerror(err)); ... }
 *   struct audiodec_info in;
 *   audiodec_info(d, &in);                  // rate, channels, length, ...
 *   int16_t buf[4096 * 8];
 *   uint64_t n;
 *   while ((n = audiodec_read_s16(d, buf, 4096)) > 0)
 *       ... n frames, in.channels samples each, interleaved
 *   audiodec_close(d);
 *
 * audiodec_open_memory() decodes from bytes the program holds (a sound
 * from its pack, say); the bytes must stay until audiodec_close().
 * audiodec_open_callbacks() (1.1) decodes a stream that arrives as it
 * comes, such as internet radio: the bytes come from a callback, the
 * length is not known (frames 0) and seeking is refused. A decoder is one
 * stream's: use one per thread of reading.
 */
#ifndef AUDIODEC_H
#define AUDIODEC_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AUDIODEC_MAX_CHANNELS 8

/* Errors (negative), for audiodec_strerror(). */
#define AUDIODEC_EOPEN        (-1)      /* the file cannot be opened or read */
#define AUDIODEC_EFORMAT      (-2)      /* not a format audiodec knows */
#define AUDIODEC_EDAMAGED     (-3)      /* the format is known, the data is not right */
#define AUDIODEC_EUNSUPPORTED (-4)      /* a variant not decoded (compressed WAV, > 8 channels) */
#define AUDIODEC_ENOMEM       (-5)

struct audiodec;

struct audiodec_info {
    const char *format;                 /* "WAV", "MP3", "FLAC", "Ogg FLAC", "Ogg Vorbis" */
    uint32_t rate;                      /* frames per second */
    uint32_t channels;                  /* 1 .. AUDIODEC_MAX_CHANNELS */
    uint32_t bits;                      /* as stored (16 for MP3 and Vorbis: what they decode to) */
    uint64_t frames;                    /* the length; 0 if not known without decoding (MP3) */
};

/* Open a file, or bytes in memory. NULL on failure, with the reason in
   *err (if err is not NULL). */
struct audiodec *audiodec_open(const char *path, int *err);
struct audiodec *audiodec_open_memory(const void *data, size_t len, int *err);

/* A stream (1.1): read(ctx, buf, len) gives up to len bytes, as many as it
   has (it may wait for them), and 0 at the end or on an error. MP3, Ogg
   Vorbis, FLAC and WAV; FLAC in Ogg only from a file or memory. */
typedef size_t (*audiodec_read_fn)(void *ctx, void *buf, size_t len);
struct audiodec *audiodec_open_callbacks(audiodec_read_fn read, void *ctx, int *err);

void audiodec_info(const struct audiodec *d, struct audiodec_info *out);

/* Decode up to `frames` frames into out, interleaved (frames * channels
   samples). Returns the frames written: fewer at the end, 0 after it. */
uint64_t audiodec_read_s16(struct audiodec *d, int16_t *out, uint64_t frames);
uint64_t audiodec_read_f32(struct audiodec *d, float *out, uint64_t frames);  /* -1.0 .. 1.0 */

/* Go to a frame (0 = the start). 0 on success, -1 if not possible (always,
   for a stream from audiodec_open_callbacks). */
int audiodec_seek(struct audiodec *d, uint64_t frame);
uint64_t audiodec_tell(const struct audiodec *d);

void audiodec_close(struct audiodec *d);

const char *audiodec_strerror(int err);
const char *audiodec_version(void);     /* "audiodec 1.1 (dr_mp3 ..., dr_flac ..., libVorbis ...)" */


#ifdef __cplusplus
}
#endif
#endif
