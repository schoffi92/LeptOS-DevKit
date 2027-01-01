#pragma once

#include <stdint.h>
#include <rat/audio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Client side of the playback service: open a stream, write samples into
 * its ring, wait for it to drain, close it. Works in native programs and
 * POSIX apps alike.
 */

struct audio_stream {
    int64_t  server;            /* audiod's pid */
    uint32_t id;                /* the stream's number in audiod */
    uint32_t frames;            /* ring capacity */
    uint32_t channels;
    struct audio_ring *ring;    /* shared with audiod */
};

/* Open a stream of 16-bit samples at `rate`, mono (1) or stereo (2).
   Returns 0 or a negative RAT_E* code (RAT_ENOENT: no audiod). */
int audio_open(struct audio_stream *s, uint32_t rate, uint32_t channels, const char *name);

/* Copy `count` frames into the ring, waiting while it is full. Returns the
   number of frames written (count, unless audiod went away: then at once,
   from the next call on, with 0. Who writes in a loop has to look). */
int64_t audio_write(struct audio_stream *s, const int16_t *frames, uint32_t count);

/* Frames that fit into the ring right now (write that many: no waiting). */
uint32_t audio_space(const struct audio_stream *s);

/* Wait until audiod has taken everything written (or timeout_ms passed:
   RAT_ETIMEOUT). Taken means mixed, which happens a little before it is heard. */
int audio_drain(struct audio_stream *s, uint32_t timeout_ms);

/* Stream volume, 0..AUDIO_VOLUME_UNITY. */
int audio_set_volume(struct audio_stream *s, uint32_t volume);

int audio_close(struct audio_stream *s);

/* The whole service: device, streams, peak level... */
int audio_get_info(struct audio_info *out);      /* and restarts the peak meter */
int audio_peek_info(struct audio_info *out);     /* the same, the peak meter goes on */

/* Master volume, 0..AUDIO_VOLUME_UNITY. */
int audio_set_master(uint32_t volume);

/* The speaker protection (docs/sound.md) on or off, until audiod starts
   again; root only (RAT_EPERM). `soundctl protect` keeps the choice too. */
int audio_set_protection(int on);

/* App volumes (see <rat/audio.h>): the user's volume for every stream
   named `name`, 0..AUDIO_VOLUME_UNITY. RAT_EFULL when AUDIO_APPS_MAX
   names already have one. */
int audio_set_app_volume(const char *name, uint32_t volume);

/* Every app volume and the master back to unity (a new session). */
int audio_reset_volumes(void);

/* The names with an app volume or playing now, their volumes, streams and
   peaks (the peaks start again). 0 or a negative RAT_E* code. */
int audio_list_apps(struct audio_list *out);

#ifdef __cplusplus
}
#endif
