#pragma once

/*
 * nic.h - the protocol between a network card driver and its client.
 *
 * A network card driver (e1000d, rtl8168d) registers as "eth0". It moves whole
 * Ethernet frames and knows nothing of what is in them: addresses, IP, TCP
 * are the client's business (netd, later). Only root may use it -- raw
 * frames can claim to come from anyone.
 *
 *   NIC_INFO       -> the card's MAC address and whether the link is up.
 *   NIC_SUBSCRIBE  the caller becomes the one client: it is sent a
 *                  NIC_MSG_RX message when frames have arrived.
 *   NIC_SEND       one frame (destination MAC first; no CRC: the card adds it).
 *   NIC_RECV       -> the next frame that arrived, or len 0 if none is waiting.
 *
 * Receiving is "tell, then fetch": the driver sends one small NIC_MSG_RX
 * notice when frames come in, and the client calls NIC_RECV until it gets
 * len 0. Only then is the next notice sent, so a busy link does not flood
 * the client's mailbox with notices.
 */

#include <stdint.h>

#define NIC_NAME        "eth0"

#define NIC_FRAME_MAX   1514        /* 14 header + 1500 payload, without the CRC */
#define NIC_FRAME_MIN   60          /* shorter frames are padded by the card */

enum nic_op {
    NIC_INFO = 1,
    NIC_SUBSCRIBE,
    NIC_SEND,
    NIC_RECV,
};

/* A message (not a call) the driver sends to the subscribed client. */
#define NIC_MSG_RX      0x4E01

struct nic_request {
    uint32_t op;
    uint32_t len;                   /* NIC_SEND: bytes in frame */
    uint8_t  frame[NIC_FRAME_MAX];
};

struct nic_reply {
    int64_t  status;                /* 0, or a RAT_E* error */
    uint8_t  mac[6];                /* NIC_INFO */
    uint8_t  link_up;               /* NIC_INFO: 1 = cable in, link negotiated */
    uint8_t  pad;
    uint32_t speed;                 /* NIC_INFO: Mbit/s, when the link is up */
    uint32_t len;                   /* NIC_RECV: bytes in frame (0: none waiting) */
    uint8_t  frame[NIC_FRAME_MAX];
};
