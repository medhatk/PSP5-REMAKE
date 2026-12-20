#ifndef MOCK_PSPINIT_H
#define MOCK_PSPINIT_H

#define PSP_INIT_KEYCONFIG_GAME 0x200

int         sceKernelInitKeyConfig(void);
const char *sceKernelInitFileName(void);

#endif
