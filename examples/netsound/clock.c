/*
 * clock.c - how fast to play a stream whose sender has another clock
 * (clock.h).
 */
#include "clock.h"

void clock_reset(struct clock *c)
{
    c->sum = 0;
}

/*
 * Two parts make the speed:
 *
 *   early / 10     answers what is wrong now: 5 ms too much is played away
 *                  0.05 % faster. Alone it would always leave a rest, for
 *                  without anything wrong it does nothing, and a clock that
 *                  is off needs a correction all the time.
 *   sum / 400      remembers: it grows as long as anything is wrong, and
 *                  stays when nothing is. Then it is just the difference of
 *                  the two clocks.
 *
 * The factors belong together: with a = 1/10 and b = a * a / 4 = 1/400 the
 * stock comes back in about a minute, without swinging to and fro.
 */
double clock_speed(struct clock *c, double early)
{
    double sum = c->sum + early;
    double off = early / 10 + sum / 400;
    /* At a limit the sum may come back, but not grow further that way: after
       a long disturbance it would take as long to come down again. */
    if (off > CLOCK_MOST) {
        off = CLOCK_MOST;
        if (early > 0)
            sum = c->sum;
    } else if (off < -CLOCK_MOST) {
        off = -CLOCK_MOST;
        if (early < 0)
            sum = c->sum;
    }
    c->sum = sum;
    return 1 + off;
}
