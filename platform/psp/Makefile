# Invoked from build/psp by the root Makefile.
TARGET = sanopendreas
OBJS = main.o sound.o world.o actors.o pedmove_core.o collision.o terrain.o mem.o log.o
VPATH = ../../platform/psp:../../src/game:../../platform/pc/mem:../../platform/pc/platform
INCDIR = ../.. ../../src ../../platform/pc
CFLAGS = -O2 -Wall -Wextra -Werror -MMD -MP -ffunction-sections -fdata-sections -DSANOPENDREAS_PSP
LDFLAGS = -Wl,--gc-sections
CXXFLAGS = -std=c++17 -fno-exceptions -fno-rtti
LIBS = -lpspaudio -lpspgum -lpspgu -lpsppower -lz -lm
BUILD_PRX = 1
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = SanOpendreas
PSPSDK := $(shell psp-config --pspsdk-path)
# PPSSPP needs an explicit large-memory request for the 64 MiB target.
override EXPAND_MEMORY = 1
include $(PSPSDK)/lib/build.mak
-include $(OBJS:.o=.d)
PARAM.SFO: ../../platform/psp/Makefile
