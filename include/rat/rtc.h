#pragma once

#include <stdint.h>

/*
 * The real-time clock driver (registered as "rtc").
 *
 * LeptOS keeps the battery-backed clock in UTC; the time zone is the
 * system's setting (/etc/timezone, lib/tz.h). The driver reads the chip
 * once, at the start, to the second's edge, and from then on keeps the
 * wall clock as an epoch: the moment the machine started, in nanoseconds
 * since 1970-01-01 00:00 UTC. The time now is that plus the time since
 * boot (sys_clock), so it never drifts from the kernel's clock and never
 * jumps unless someone sets it.
 *
 * Requests (the call's first byte):
 *
 *   RTC_GET    ('t', or any other byte): struct rtc_time, the time now
 *              (UTC), to the second
 *   RTC_EPOCH  int64_t: the epoch; the time now in nanoseconds since 1970
 *              is it plus sys_clock()
 *   RTC_SET    struct rtc_set: set the clock (root only). The epoch takes
 *              the new time at once; the chip is written at the next
 *              whole second, so the next boot starts from it. The answer is
 *              an int64_t: 0, RAT_EPERM (not root) or RAT_EINVAL (a time
 *              outside 2000-2099, which the chip cannot keep).
 */

#define RTC_GET   't'
#define RTC_EPOCH 'e'
#define RTC_SET   's'

struct rtc_time {
    uint16_t year;          /* e.g. 2026 */
    uint8_t month;          /* 1..12 */
    uint8_t day;            /* 1..31 */
    uint8_t hour;           /* 0..23 */
    uint8_t minute;
    uint8_t second;
    uint8_t weekday;        /* 0 = Sunday (computed from the date) */
};

struct rtc_set {
    uint8_t op;             /* RTC_SET */
    uint8_t reserved[7];
    int64_t wall_ns;        /* the time now: nanoseconds since 1970, UTC */
};
