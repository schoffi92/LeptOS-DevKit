/*
 * filter.c - the sound between two samples (filter.h).
 */
#include <math.h>

#include "filter.h"

#define PI 3.14159265358979323846

/* The Bessel function I0, for the Kaiser window. */
static double bessel(double x)
{
    double sum = 1, term = 1;
    for (int k = 1; k < 40; k++) {
        term *= (x / 2 / k) * (x / 2 / k);
        sum += term;
    }
    return sum;
}

void filter_init(struct filter *f, double from, double to)
{
    double cut = (to < from ? to / from : 1.0) * 0.92;  /* 1.0: half the rate */
    for (int p = 0; p <= FILTER_PHASES; p++) {
        double sum = 0, tap[FILTER_TAPS];
        for (int t = 0; t < FILTER_TAPS; t++) {
            double x = t - (FILTER_HALF - 1) - (double)p / FILTER_PHASES;
            double w = x / FILTER_HALF;
            double window = w * w < 1 ? bessel(8 * sqrt(1 - w * w)) / bessel(8) : 0;
            tap[t] = (fabs(x) < 1e-9 ? cut : sin(PI * cut * x) / (PI * x)) * window;
            sum += tap[t];
        }
        for (int t = 0; t < FILTER_TAPS; t++)
            f->tap[p][t] = (float)(tap[t] / sum);
    }
}

float filter_at(const struct filter *f, const float *ring, uint32_t mask, int64_t i, float frac)
{
    float at = frac * FILTER_PHASES;
    int p = (int)at;
    float mix = at - (float)p, a = 0, b = 0;
    const float *ta = f->tap[p], *tb = f->tap[p + 1];
    uint32_t from = (uint32_t)i - (FILTER_HALF - 1);
    for (uint32_t t = 0; t < FILTER_TAPS; t++) {
        float v = ring[(from + t) & mask];
        a += v * ta[t];
        b += v * tb[t];
    }
    return a + (b - a) * mix;
}
