/* porttime.h - PortMidi's clock: milliseconds (../leptos.c). */
#ifndef PORTTIME_H
#define PORTTIME_H
#include <stdint.h>
typedef int32_t PtTimestamp;
PtTimestamp Pt_Time(void);
#endif
