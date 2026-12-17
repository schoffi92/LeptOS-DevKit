#pragma once

#include <stdint.h>

/*
 * The real-time clock driver (registered as "rtc").
 *
 * A call with any request (one byte is enough) is answered with the
 * current date and time as the battery-backed clock keeps it. On PCs that
 * is usually local time; the clock does not say which time zone.
 */

struct rtc_time {
    uint16_t year;          /* e.g. 2026 */
    uint8_t month;          /* 1..12 */
    uint8_t day;            /* 1..31 */
    uint8_t hour;           /* 0..23 */
    uint8_t minute;
    uint8_t second;
    uint8_t weekday;        /* the chip's register, as is: often wrong or
                               unset; compute it from the date instead */
};
