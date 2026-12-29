/* compat.h - put before every file of MuPDF: what LeptOS's libc lacks. */
#ifndef PDFVIEW_COMPAT_H
#define PDFVIEW_COMPAT_H
#include <time.h>

static inline __attribute__((unused)) time_t leptos_timegm(struct tm *t)
{
    int64_t y = t->tm_year + (int64_t)1900 - (t->tm_mon < 2), era = (y >= 0 ? y : y - 399) / 400;
    int64_t in = y - era * 400, day = (153 * ((t->tm_mon + 10) % 12) + 2) / 5 + t->tm_mday - 1;
    int64_t days = era * 146097 + in * 365 + in / 4 - in / 100 + day - 719468;
    return (time_t)(days * 86400 + t->tm_hour * 3600 + t->tm_min * 60 + t->tm_sec);
}
#define timegm leptos_timegm
#endif
