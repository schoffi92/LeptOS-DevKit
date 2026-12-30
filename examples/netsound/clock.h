#pragma once
/*
 * clock.h - keeping two computers' clocks together.
 *
 * The sender's 48000 frames a second and ours are not the same: each card
 * has a crystal of its own, some 0.001 to 0.02 % off. With 0.01 % the sound
 * that waits here grows (or shrinks) by 0.36 s in an hour. So the receiver
 * plays the stream a little faster or slower than it came, by this:
 */
struct clock {
    double sum;                 /* of all `early` so far: it holds what the clocks differ by */
};

/* A stream begins: nothing is known about its clock. */
void clock_reset(struct clock *c);

/* Called once a second. `early` is how much more sound waits than should,
   in seconds, as a mean over that second: 0.005 is 5 ms too much, -0.005 is
   5 ms too little. Returns the speed to play at for the next second: 1.0 as
   it came, 1.0001 is 0.01 % faster (which makes the waiting sound less). */
double clock_speed(struct clock *c, double early);

#define CLOCK_MOST 0.001        /* never more than 0.1 % off: nobody hears that */
