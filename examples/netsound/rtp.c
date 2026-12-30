/*
 * rtp.c - RTP packets with 16-bit stereo sound (rtp.h).
 */
#include "rtp.h"

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

void rtp_header(uint8_t *packet, uint16_t sequence, uint32_t stamp, uint32_t source)
{
    packet[0] = 2 << 6;                 /* version 2 */
    packet[1] = RTP_TYPE;
    packet[2] = (uint8_t)(sequence >> 8);
    packet[3] = (uint8_t)sequence;
    put32(packet + 4, stamp);
    put32(packet + 8, source);
}

static void sample(uint8_t *to, float v)
{
    v *= 32767;
    int i = v >= 32767 ? 32767 : v <= -32767 ? -32767 : v == v ? (int)(v + (v < 0 ? -0.5f : 0.5f)) : 0;
    to[0] = (uint8_t)((unsigned)i >> 8);
    to[1] = (uint8_t)i;
}

void rtp_frame(uint8_t *to, float left, float right)
{
    sample(to, left);
    sample(to + 2, right);
}

int rtp_parse(const uint8_t *packet, size_t size, struct rtp *r)
{
    if (size < RTP_HEADER || packet[0] >> 6 != 2)
        return -1;
    unsigned type = packet[1] & 0x7F;
    if (type != 10 && type < 96)
        return -1;
    size_t head = RTP_HEADER + 4u * (packet[0] & 15);
    if (packet[0] & 0x10) {             /* an extension: 4 bytes, then its words */
        if (size < head + 4)
            return -1;
        head += 4 + 4u * ((size_t)packet[head + 2] << 8 | packet[head + 3]);
    }
    if (packet[0] & 0x20) {             /* padding: the last byte says how much */
        if (packet[size - 1] == 0 || packet[size - 1] > size)
            return -1;
        size -= packet[size - 1];
    }
    if (size <= head || (size - head) % 4)
        return -1;
    r->rate = type == 10 ? 44100 : 48000;
    r->sequence = (uint16_t)(packet[2] << 8 | packet[3]);
    r->stamp = get32(packet + 4);
    r->source = get32(packet + 8);
    r->frames = (uint32_t)(size - head) / 4;
    r->samples = packet + head;
    return 0;
}
