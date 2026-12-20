#ifndef MOCK_PSPRTC_H
#define MOCK_PSPRTC_H

#include <pspkernel.h>

typedef struct {
    u16 year;
    u16 month;
    u16 day;
    u16 hour;
    u16 minute;
    u16 second;
    u32 microsecond;
} ScePspDateTime;

int sceRtcGetCurrentClockLocalTime(ScePspDateTime *time);
int sceRtcGetCurrentClock(ScePspDateTime *time, int tz);
int sceRtcGetCurrentTick(u64 *tick);
int sceRtcSetTick(ScePspDateTime *time, const u64 *tick);

#endif
