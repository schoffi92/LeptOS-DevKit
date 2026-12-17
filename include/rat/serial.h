#pragma once

#include <stdint.h>

/*
 * Protocol of the serial driver (registered as "serial"). Clients use
 * call(): the request is a serial_request, followed for SERIAL_WRITE by the
 * bytes; the reply is a serial_reply, followed for SERIAL_READ by the bytes.
 *
 * SERIAL_READ waits until at least one byte has arrived, then returns what
 * is there (up to `length`). One reader at a time.
 */

#define SERIAL_DATA_MAX 4096

enum serial_op {
    SERIAL_WRITE = 1,
    SERIAL_READ  = 2,
};

struct serial_request {
    uint32_t op;
    uint32_t length;
};

struct serial_reply {
    int64_t status;     /* bytes written or read, or a negative RAT_E* code */
};
