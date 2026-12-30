#pragma once
/*
 * rtp.h - the packets: RTP (RFC 3550) with 16-bit stereo sound (L16, RFC
 * 3551). Payload type 10 is 44100 Hz; 96 and up are agreed on by the two
 * ends: 48000 Hz here.
 */
#include <stddef.h>
#include <stdint.h>

#define RTP_PORT   5004
#define RTP_HEADER 12
#define RTP_TYPE   96
#define RTP_FRAMES 240                  /* in a packet of ours: 5 ms */

struct rtp {
    uint32_t       rate;                /* 44100 or 48000 */
    uint32_t       stamp;               /* the first frame's number */
    uint32_t       source;              /* a random number: another one, another stream */
    uint16_t       sequence;
    uint32_t       frames;
    const uint8_t *samples;             /* left, right, ... high byte first */
};

/* Writes the header (RTP_HEADER bytes). */
void rtp_header(uint8_t *packet, uint16_t sequence, uint32_t stamp, uint32_t source);

/* Two samples, -1.0 to 1.0, as 4 bytes. */
void rtp_frame(uint8_t *to, float left, float right);

/* What is in a packet from the network. 0, or -1: not such a packet. */
int rtp_parse(const uint8_t *packet, size_t size, struct rtp *r);
