# PSP5 REMAKE – Lightweight kernel PRX plugin for themed in-game HOME menu
# Uses unscrambled scePower/sceRtc/sceDisplay stubs + universal SystemCtrlForKernel
# + standard libpspkernel stubs for maximum 6.60 & 6.61 / ARK-4 & ARK-5 compatibility.
TARGET = psp5_home
OBJS = main.o menu_ui.o fb.o

CFLAGS = -Os -G0 -Wall -Wno-unused-parameter
ASFLAGS = $(CFLAGS)

BUILD_PRX = 1
PRX_EXPORTS = exports.exp
USE_KERNEL_LIBC = 1
USE_KERNEL_LIBS = 1
PSP_FW_VERSION = 660

LIBS = -lpspsystemctrl_kernel -lpsppower -lpsprtc -lpspdisplay

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
