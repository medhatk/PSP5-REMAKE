#ifndef MOCK_PSPCTRL_H
#define MOCK_PSPCTRL_H

#include <pspkernel.h>

#define PSP_CTRL_UP       0x000010u
#define PSP_CTRL_RIGHT    0x000020u
#define PSP_CTRL_DOWN     0x000040u
#define PSP_CTRL_LEFT     0x000080u
#define PSP_CTRL_CIRCLE   0x002000u
#define PSP_CTRL_CROSS    0x004000u
#define PSP_CTRL_HOME     0x010000u
#define PSP_CTRL_HOLD     0x020000u
#define PSP_CTRL_VOLUP    0x100000u
#define PSP_CTRL_VOLDOWN  0x200000u
#define PSP_CTRL_NOTE     0x800000u

typedef struct {
    u32 TimeStamp;
    u32 Buttons;
    u8  Lx;
    u8  Ly;
    u8  Rsrv[6];
} SceCtrlData;

int sceCtrlPeekBufferPositive(SceCtrlData *pad, int count);

#endif
