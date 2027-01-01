#pragma once

#include <stdint.h>

/*
 * Protocol of the playback service ("audio", the program audiod).
 *
 * audiod sits between the programs that make sound and the one sound driver
 * that is attached (AC'97, HD Audio, Sound Blaster 16, USB, or the null driver):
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
 *
 * The microphone goes the other way. A driver whose card can record says so
 * after attaching (AUDIO_MIC) and gets a second ring, which it writes: 16-bit
 * stereo at the rate of the device ring, by the same clock. The microphone is
 * then a node in the graph (below), AUDIO_MIC_NAME. The driver records only
 * between AUDIO_MSG_MIC 1 and 0, that is while a link leads from that node:
 * when nobody listens, the hardware is off.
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
    uint32_t period;        /* the microphone's ring: frames the driver writes at a time */
    uint32_t reserved0;
    uint64_t reserved[3];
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
#define AUDIO_PLUGGED       1           /* AUDIO_ATTACH: a card the user plugged in */
#define AUDIO_MIC_NAME      "Microphone"
#define AUDIO_MASTER        0xFFFFFFFF  /* AUDIO_VOLUME: the master volume */
#define AUDIO_APPS_MAX      32          /* names with a volume of their own */
#define AUDIO_CONF_PATH     "/etc/audio.conf"   /* "protect off": read when audiod starts */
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
    AUDIO_PROTECT = 10, /* root only: volume 1 or 0, the speaker protection on or off -> 0 */

    /* The graph: struct audio_graph_request. */
    AUDIO_NODE_ADD    = 11, /* name, ins, outs, delay, command (AUDIO_BY_*) -> stream (the
                               node's number), shm_id, frames */
    AUDIO_NODE_REMOVE = 12, /* from: a node of the caller's own -> 0 */
    AUDIO_LINK        = 13, /* from, out, to, in -> 0 */
    AUDIO_UNLINK      = 14, /* the same */
    AUDIO_GRAPH       = 15, /* -> struct audio_graph */
    AUDIO_TRANSPORT   = 16, /* command, value -> struct audio_transport_reply */
    AUDIO_NODE_WAIT   = 17, /* from: a node added AUDIO_BY_CALL, value: the block it
                               finished (0: none) -> 0 when there is another one;
                               RAT_ENOENT: the node is gone */

    AUDIO_NODE_HELPER = 21, /* from: a node of the caller's own added AUDIO_BY_CALL, value: a
                               process of the same user -> 0: its first thread is as urgent
                               as the node's, until the node goes or it ends. RAT_ENOPROC;
                               RAT_EPERM; RAT_EFULL: AUDIO_HELPERS_MAX already */

    AUDIO_TOP         = 19, /* (struct audio_graph_request) -> struct audio_top */
    AUDIO_LEAVE       = 20, /* a driver, attached or waiting (struct audio_request): its
                               card is gone -> 0 */
    AUDIO_MIC         = 18, /* the attached driver only (struct audio_request): it can
                               record -> shm_id, frames */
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
    uint32_t stream;            /* AUDIO_CLOSE, AUDIO_VOLUME; AUDIO_ATTACH: AUDIO_PLUGGED or 0 */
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
    uint32_t peak;                      /* loudest mixed sample since the last AUDIO_INFO,
                                           before the speaker protection */
    uint32_t master_volume;
    uint32_t xruns;                     /* the device ring ran dry (audiod too slow) */
    uint32_t protection;                /* 1: the speaker protection is on */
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

/* ---- The graph ------------------------------------------------------------ */

/*
 * Inside audiod the sound goes through a graph: nodes with input and output
 * ports, and links from outputs to inputs (docs/sound.md, "The audio graph").
 * A program may add nodes of its own: a software sound card, an effect, a
 * recorder. A port is one channel of float samples, -1.0 to 1.0, at the
 * card's rate.
 *
 * AUDIO_NODE_ADD gives the node's program its shared memory: struct
 * audio_node_memory, then AUDIO_BLOCK floats for each input port, then for
 * each output port. For every block audiod
 *
 *   - takes the outputs of the block before, if the node has finished it,
 *   - fills in the inputs and the header, `block` last,
 *   - sends AUDIO_MSG_BLOCK.
 *
 * The program works from the inputs to the outputs, stores the block's number
 * in `done`, and sends AUDIO_MSG_DONE. So a node's sound goes on one block
 * after it came: that much delay each node adds. A node that is not done in
 * time is silent for that block, and counted late; nobody else is held up.
 *
 * A program that needs its mailbox for itself, such as one with windows, adds
 * its node AUDIO_BY_CALL: then there are no messages, and a thread of it calls
 * AUDIO_NODE_WAIT, which is "done" and "wait for the next" in one. libsound
 * (lib/sound/lsound.h) works this way.
 *
 * A node goes when it is removed or its program ends. An input of the card
 * that loses its last link that way is linked to Programs again: an effect
 * that crashes does not take the sound with it. New nodes have no
 * links. Adding nodes and changing links takes membership of the group
 * AUDIO_GROUP; who may link which nodes is lib/audiorule.c's to say.
 */
#define AUDIO_GROUP      "audio"
#define AUDIO_NODES_MAX  16             /* audiod's own three among them */
#define AUDIO_PORTS_MAX  32             /* of a node, in each direction */
#define AUDIO_LINKS_MAX  128
#define AUDIO_BLOCK      256            /* frames in a block */
#define AUDIO_NODES_EACH 4              /* nodes of one program, at most */
#define AUDIO_HELPERS_MAX 32            /* of one node */
#define AUDIO_SYSTEM     0xFFFFFFFF     /* the owner of audiod's own nodes */
#define AUDIO_DELAY_MAX  (1 << 20)

/* How urgent the threads are that sound waits for (RAT_PROC_SETRT). */
#define AUDIO_RT_DRIVER  3
#define AUDIO_RT_AUDIOD  2
#define AUDIO_RT_NODE    1              /* one in AUDIO_NODE_WAIT */

/* How a node's program hears of a block. */
#define AUDIO_BY_MESSAGE 0
#define AUDIO_BY_CALL    1

/* Playing together: every node hears in each block's header whether the
   music runs, where it is and how fast. Whoever may add nodes may change it;
   a change counts from the next block on. */
struct audio_transport {
    uint32_t playing;
    uint32_t tempo;             /* beats a minute, times 1000 */
    uint64_t position;          /* in frames; moves on while it plays */
};

enum audio_transport_command {
    AUDIO_T_GET = 0, AUDIO_T_PLAY, AUDIO_T_STOP,
    AUDIO_T_LOCATE,             /* value: the position */
    AUDIO_T_TEMPO,              /* value: AUDIO_TEMPO_MIN..MAX */
};
#define AUDIO_TEMPO_MIN 1000
#define AUDIO_TEMPO_MAX 999000

struct audio_transport_reply {
    int64_t status;
    struct audio_transport transport;
};

struct audio_node_memory {
    uint64_t block;             /* the block to work on, from 1 on */
    uint64_t frame;             /* its first frame's number, since audiod started */
    int64_t  time;              /* when that is heard, by sys_clock(); the time
                                   the sound spends in the driver is not in it */
    uint32_t frames;            /* in this block: AUDIO_BLOCK now, never more */
    uint32_t rate;              /* the card's; another card may have another */
    struct audio_transport transport;       /* at that first frame */
    uint64_t done;              /* written by the program: the block it finished */
    uint64_t took;              /* ... and how long that took it, in ns (for AUDIO_TOP) */
    uint64_t reserved[8];
    float    data[];            /* ins * AUDIO_BLOCK, then outs * AUDIO_BLOCK */
};

_Static_assert(sizeof(struct audio_node_memory) == 128, "audio_node_memory header must be 128 bytes");

struct audio_graph_request {
    uint32_t op;
    uint32_t from, out;         /* a node's number, and which output of it */
    uint32_t to, in;
    uint32_t ins, outs;         /* AUDIO_NODE_ADD: how many ports */
    uint32_t delay;             /* AUDIO_NODE_ADD: frames the program itself holds back */
    uint32_t command;           /* AUDIO_TRANSPORT, AUDIO_NODE_ADD */
    uint32_t reserved;
    uint64_t value;
    char     name[AUDIO_NAME_MAX];
};

struct audio_graph_node {
    uint32_t id;                /* its number: never used again after it */
    uint32_t uid;               /* whose, or AUDIO_SYSTEM */
    uint32_t ins, outs;
    uint32_t delay;             /* frames from its inputs to its outputs; the microphone:
                                   from the driver's ring */
    uint32_t late;              /* blocks it was not done with in time */
    char     name[AUDIO_NAME_MAX];
};

struct audio_graph_link {
    uint32_t from, out, to, in;
};

struct audio_graph {
    int64_t  status;
    uint32_t nodes, links;      /* how many of each */
    struct audio_transport transport;
    struct audio_graph_node node[AUDIO_NODES_MAX];
    struct audio_graph_link link[AUDIO_LINKS_MAX];
};

/* AUDIO_TOP: how long the nodes work, and what was late. Times are in
   microseconds, over the last full second; clocks are sys_clock's. */
#define AUDIO_EVENTS_MAX 16

struct audio_top_node {
    uint32_t id, late;          /* late: blocks, as in struct audio_graph_node */
    uint32_t average, most;     /* working on one block */
    int64_t  last_late;         /* when; 0: never */
    char     name[AUDIO_NAME_MAX];
};

/* A node was late (the first block of several in a row), or, id 0, the card
   had nothing to play. */
struct audio_top_event {
    int64_t  time;
    uint32_t id, reserved;
    char     name[AUDIO_NAME_MAX];
};

struct audio_top {
    int64_t  status;
    int64_t  now;
    uint32_t rate, block;       /* the card's; frames in a block */
    uint32_t ahead;             /* frames audiod keeps ready for the driver */
    uint32_t dropouts;          /* times the card had nothing to play */
    uint32_t average, most;     /* audiod's own work on a block */
    uint32_t nodes, events;     /* how many of each */
    struct audio_top_node  node[AUDIO_NODES_MAX];       /* programs' nodes, and the microphone */
    struct audio_top_event event[AUDIO_EVENTS_MAX];     /* the newest first */
};

/* ---- Messages ------------------------------------------------------------ */

/* audiod -> a node's program: a block is ready (data: the node's number, u32).
   Back: it is done (the same data). */
#define AUDIO_MSG_BLOCK    0x2002
#define AUDIO_MSG_DONE     0x2003

/* Driver -> audiod: I have taken another period from the device ring. */
#define AUDIO_MSG_CONSUMED 0x2000

/* audiod -> driver: another driver replaces you: unmap the rings and play
   silence. A real card displaces the null driver, one that was plugged in
   (AUDIO_PLUGGED) displaces a built-in one. AUDIO_MSG_ATTACH: that one has
   gone, attach again. It also comes to a driver whose AUDIO_ATTACH was
   answered RAT_EEXIST. */
#define AUDIO_MSG_DETACH   0x2001
#define AUDIO_MSG_ATTACH   0x2005

/* audiod -> driver: record (data: u32 1) or stop recording (0). */
#define AUDIO_MSG_MIC      0x2004
