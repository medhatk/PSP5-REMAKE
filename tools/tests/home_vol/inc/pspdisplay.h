#ifndef MOCK_PSPDISPLAY_H
#define MOCK_PSPDISPLAY_H

#define PSP_DISPLAY_SETBUF_IMMEDIATE 0

int sceDisplayWaitVblankStart(void);
int sceDisplayGetFrameBuf(void **topaddr, int *bufferwidth, int *pixelformat, int sync);

#endif
