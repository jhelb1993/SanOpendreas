.DEFAULT_GOAL := switch
DEVKITPRO ?= /opt/devkitpro
export DEVKITPRO
DEVKITA64 ?= $(DEVKITPRO)/devkitA64
NX := $(DEVKITPRO)/libnx
PORTS := $(DEVKITPRO)/portlibs/switch
PREFIX := $(DEVKITA64)/bin/aarch64-none-elf-
CC := $(PREFIX)gcc
CXX := $(PREFIX)g++
OUT := build/switch
APP := $(OUT)/sanopendreas
ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -ftls-model=local-exec -fPIE
BASE := $(ARCH) -D__SWITCH__ -D_REENTRANT -isystem $(NX)/include
FLAGS := $(BASE) -Iplatform/switch/compat -I. -Isrc -Iplatform/pc -isystem $(PORTS)/include -isystem $(PORTS)/include/SDL2 \
         -O2 -Wall -Wextra -Werror -ffunction-sections -fdata-sections -MMD -MP
include platform/pc/sources.mk
include tools/omp.mk
SDL_C += platform/pc/main_sdl.c platform/switch/runtime.c
SDL_CPP += platform/pc/udp.cpp
OBJECTS := $(addprefix $(OUT)/,$(SDL_C:.c=.o) $(SDL_CPP:.cpp=.o))
$(OUT)/src/multiplayer/session.o: build/mp/protocol.h
TLS_OUT := $(OUT)/tls
TLS_CC := $(CC)
TLS_CXX := $(CXX)
TLS_AR := $(PREFIX)ar
TLS_FLAGS := $(BASE)
TLS_HANDHELD := 1
include tools/tls.mk
AAC_STREAM := $(OUT)/platform/pc/audio_stream.o
AAC_CC := $(CC) $(BASE)
AAC_FLAGS := CPPFLAGS
include platform/pc/aac.mk
.PHONY: switch
switch: $(APP).nro
$(OUT)/%.o: %.cpp platform/switch/Makefile
	@mkdir -p $(@D)
	@echo "[switch] $<"
	@$(CXX) $(FLAGS) $(CPPFLAGS) -std=gnu++17 -fno-exceptions -fno-rtti -c $< -o $@
$(OUT)/%.o: %.c platform/switch/Makefile
	@mkdir -p $(@D)
	@echo "[switch] $<"
	@$(CC) $(FLAGS) $(CPPFLAGS) -DPC_PROFILE='"switch"' -std=gnu11 -c $< -o $@
$(APP).elf: $(OBJECTS) $(AAC_OBJ) $(TLS_LIB)
	$(CXX) $(ARCH) -specs=$(NX)/switch.specs -Wl,-Map,$(APP).map -o $@ $^ \
	    -L$(PORTS)/lib -L$(NX)/lib -lSDL2 -lEGL -lglapi -ldrm_nouveau -lz -lpthread -lnx -lm
$(APP).nacp: platform/switch/Makefile
	@mkdir -p $(@D)
	$(DEVKITPRO)/tools/bin/nacptool --create SanOpendreas SanOpendreas 0.1.0 $@
$(APP).nro: $(APP).elf $(APP).nacp
	$(DEVKITPRO)/tools/bin/elf2nro $< $@ --icon=$(NX)/default_icon.jpg --nacp=$(APP).nacp
-include $(OBJECTS:.o=.d)
