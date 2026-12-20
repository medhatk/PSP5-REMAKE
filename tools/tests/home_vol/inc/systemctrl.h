#ifndef MOCK_SYSTEMCTRL_H
#define MOCK_SYSTEMCTRL_H

#include <pspkernel.h>

u32 sctrlHENFindFunction(const char *mod, const char *lib, u32 nid);
int sctrlHENIsSystemBooted(void);
int sctrlKernelExitVSH(void *param);

#endif
