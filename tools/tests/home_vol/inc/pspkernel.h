#ifndef MOCK_PSPKERNEL_H
#define MOCK_PSPKERNEL_H

#include <stdint.h>
#include <stddef.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int      SceUID;
typedef size_t   SceSize;
typedef unsigned int SceUInt;

#define PSP_MODULE_KERNEL 0x1000
#define PSP_MODULE_INFO(name, attr, major, minor)

#define PSP_O_RDONLY 0x0001

#define PSP_THREAD_ATTR_USER 0x80000000u
#define PSP_THREAD_SUSPEND   0x08
#define PSP_THREAD_STOPPED   0x10
#define PSP_THREAD_KILLED    0x20

#define SCE_KERNEL_TMID_Thread 1

typedef struct {
    SceSize size;
    u32     attr;
    int     status;
} SceKernelThreadInfo;

typedef int (*SceKernelThreadEntry)(SceSize args, void *argp);

SceUID sceIoOpen(const char *path, int flags, int mode);
int    sceIoRead(SceUID fd, void *buf, int size);
int    sceIoClose(SceUID fd);

SceUID sceKernelGetThreadId(void);
int    sceKernelGetThreadmanIdList(int type, SceUID *readbuf, int readbufsize, int *idcount);
int    sceKernelReferThreadStatus(SceUID thid, SceKernelThreadInfo *info);
int    sceKernelSuspendThread(SceUID thid);
int    sceKernelResumeThread(SceUID thid);
int    sceKernelDelayThread(SceUInt delay);
void   sceKernelDcacheWritebackInvalidateRange(const void *p, unsigned int size);
void  *sceKernelFindModuleByName(const char *name);
SceUID sceKernelCreateThread(const char *name, SceKernelThreadEntry entry, int prio,
                             int stackSize, u32 attr, void *opt);
int    sceKernelStartThread(SceUID thid, SceSize arglen, void *argp);
int    sceKernelWaitThreadEnd(SceUID thid, SceUInt *timeout);
int    sceKernelDeleteThread(SceUID thid);
int    sceKernelTerminateDeleteThread(SceUID thid);

#endif
