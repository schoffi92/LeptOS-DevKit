#pragma once

#include <stdint.h>

/*
 * Protocol of the playback service ("audio", the program audiod).
 *
 * audiod sits between the programs that make sound and the one sound driver
 * that is running (AC'97, HD Audio, Sound Blaster 16, or the null driver):
 *
 *   program --stream ring--> audiod --device ring--> driver --DMA--> card
 *
 * Both kinds of ring are shared memory that audiod creates and grants to the
 * other side, so samples never travel through calls: a call only sets a
 * ring up (AUDIO_OPEN, AUDIO_ATTACH) or changes a setting.
 *
 * Stream ring (one per AUDIO_OPEN): the program writes 16-bit signed samples
 * at its own rate, mono or stereo, and advances write_pos; audiod reads,
 * resamples to the device rate, applies the stream volume, mixes, and
 * advances read_pos.
 *
 * Device ring (one, for the attached driver): audiod writes the finished mix
 * (16-bit stereo at the device's rate); the driver copies it into its DMA
 * buffers, advances read_pos, and after every period it played sends
 * audiod an AUDIO_MSG_CONSUMED message. That message is audiod's clock: it
 * then mixes enough to keep the ring half full. The hardware sets the pace,
 * so audiod needs no timer of its own.
 */

/* ---- Rings ---------------------------------------------------------------- */

/*
 * The positions count frames since the ring was made and never wrap; the
 * slot of frame n is n & (frames - 1) (frames is a power of two). So
 * write_pos - read_pos is the number of frames waiting, and each position
 * has exactly one writer, which is what lets two processes share the ring
 * without a lock.
 *
 * The other side can scribble on the header, so audiod trusts none of it:
 * it keeps its own copy of frames, channels and rate, and of the position
 * it writes, and clamps the position it reads.
 */
struct audio_ring {
    uint64_t write_pos;     /* frames written so far (the producer's) */
    uint64_t read_pos;      /* frames read so far    (the consumer's) */
    uint32_t frames;        /* capacity in frames, a power of two */
    uint32_t channels;      /* 1 or 2 (device rings: always 2) */
    uint32_t rate;          /* frames per second */
    uint32_t xruns;         /* device ring: times the driver found it empty */
    uint64_t reserved[4];
    int16_t  data[];        /* frames * channels samples, interleaved L R */
};

_Static_assert(sizeof(struct audio_ring) == 64, "audio_ring header must be 64 bytes");

/* ---- Calls --------------------------------------------------------------- */

#define AUDIO_RATE_MIN      4000
#define AUDIO_RATE_MAX      96000
#define AUDIO_STREAMS_MAX   16
#define AUDIO_RING_MIN      1024        /* frames */
#define AUDIO_RING_MAX      65536
#define AUDIO_NAME_MAX      16
#define AUDIO_VOLUME_UNITY  256         /* volume 0..256: 256 = unchanged */
#define AUDIO_MASTER        0xFFFFFFFF  /* AUDIO_VOLUME: the master volume */
#define AUDIO_APPS_MAX      32          /* names with a volume of their own */
#define AUDIO_LIST_MAX      (AUDIO_APPS_MAX + AUDIO_STREAMS_MAX)

enum audio_op {
    AUDIO_OPEN   = 1,   /* rate, channels, frames, name -> stream, shm_id, frames */
    AUDIO_CLOSE  = 2,   /* stream -> 0 */
    AUDIO_VOLUME = 3,   /* stream (or AUDIO_MASTER), volume -> 0 */
    AUDIO_INFO   = 4,   /* -> info (and starts a new peak measurement) */
    AUDIO_ATTACH = 5,   /* drivers, root only: name, rate, frames -> shm_id, frames */
    AUDIO_PEEK   = 6,   /* -> info, like AUDIO_INFO, but the peak measurement goes on */
    AUDIO_APP_VOLUME = 7,   /* name, volume -> 0 */
    AUDIO_RESET  = 8,   /* -> 0: every app volume and the master back to unity */
    AUDIO_LIST   = 9,   /* -> struct audio_list (a bigger reply than audio_reply) */
};

/*
 * App volumes. A stream's name (AUDIO_OPEN's `name`: "doom", "doom-music",
 * "leptgp") stands for the program that plays it. Each name may have a volume
 * of its own, set by the volume mixer: it scales every stream of that name,
 * those open now and those opened later. What is heard is
 *
 *     sample * stream volume * app volume * master volume
 *
 * The stream volume is the program's own (AUDIO_VOLUME on its stream); the
 * app and master volumes are the user's. Like the master volume, any program
 * may set them. An app volume of AUDIO_VOLUME_UNITY forgets the name.
 */

struct audio_request {
    uint32_t op;
    uint32_t stream;            /* AUDIO_CLOSE, AUDIO_VOLUME */
    uint32_t rate;              /* AUDIO_OPEN, AUDIO_ATTACH */
    uint32_t channels;          /* AUDIO_OPEN: 1 or 2 */
    uint32_t frames;            /* AUDIO_OPEN, AUDIO_ATTACH: ring size wanted (0 = default) */
    uint32_t volume;            /* AUDIO_VOLUME: 0..AUDIO_VOLUME_UNITY */
    char name[AUDIO_NAME_MAX];  /* AUDIO_OPEN: who is playing; AUDIO_ATTACH: the driver */
};

struct audio_info {
    char     device[AUDIO_NAME_MAX];    /* the attached driver ("" = none) */
    uint32_t rate;                      /* the device rate */
    uint32_t streams;                   /* streams open */
    uint64_t frames_played;             /* frames the driver has taken */
    uint32_t peak;                      /* loudest mixed sample since the last AUDIO_INFO */
    uint32_t master_volume;
    uint32_t xruns;                     /* the device ring ran dry (audiod too slow) */
    uint32_t reserved;
};

struct audio_reply {
    int64_t  status;            /* 0 or a negative RAT_E* code */
    uint32_t stream;            /* AUDIO_OPEN: the stream's number */
    uint32_t frames;            /* AUDIO_OPEN, AUDIO_ATTACH: the ring's real size */
    uint64_t shm_id;            /* AUDIO_OPEN, AUDIO_ATTACH: map this */
    struct audio_info info;     /* AUDIO_INFO, AUDIO_PEEK */
};

/* AUDIO_LIST's reply: every name that has an app volume or is playing. */
struct audio_app {
    char     name[AUDIO_NAME_MAX];
    uint32_t volume;            /* the app volume (unity if none was set) */
    uint32_t streams;           /* streams of this name open now */
    uint32_t peak;              /* loudest sample it added since the last
                                   AUDIO_LIST, after every volume, master too */
    uint32_t reserved;
};

struct audio_list {
    int64_t  status;
    uint32_t count;             /* entries used in app[] */
    uint32_t master_volume;
    struct audio_app app[AUDIO_LIST_MAX];
};

/* ---- Messages ------------------------------------------------------------ */

/* Driver -> audiod: I have taken another period from the device ring. */
#define AUDIO_MSG_CONSUMED 0x2000

/* audiod -> driver: another driver replaces you (a real card displaces the
   null driver); unmap the ring and end. */
#define AUDIO_MSG_DETACH   0x2001
