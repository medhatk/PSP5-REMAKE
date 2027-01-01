#ifndef MOCK_PSPPOWER_H
#define MOCK_PSPPOWER_H

#define PSP_POWER_TICK_DISPLAY 6

int scePowerIsBatteryExist(void);
int scePowerGetBatteryLifePercent(void);
int scePowerIsBatteryCharging(void);
int scePowerIsPowerOnline(void);
int scePowerGetBatteryLifeTime(void);
int scePowerTick(int type);

#endif
