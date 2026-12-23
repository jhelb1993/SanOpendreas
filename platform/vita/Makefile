# Run from the repository root. No BlocksDS or game data required.
VITASDK ?= /usr/local/vitasdk
export PATH := $(VITASDK)/bin:$(PATH)
OUT := build/vita
CXX := $(VITASDK)/bin/arm-vita-eabi-g++
FLAGS := -std=c++17 -Wall -Wextra -Werror -O2 -I. -fno-exceptions -fno-rtti
OBJECTS := $(addprefix $(OUT)/,main.o gameplay.o input.o renderer.o world.o)
include platform/pc/sources.mk
SDL_CPP += platform/vita/udp.cpp
CC := $(VITASDK)/bin/arm-vita-eabi-gcc
SHARED_FLAGS := -Iplatform/vita/compat -I. -Isrc -Iplatform/pc -I$(VITASDK)/arm-vita-eabi/include/SDL2 -ffunction-sections -fdata-sections -MMD -MP
OBJECTS += $(addprefix $(OUT)/shared/,$(SDL_C:.c=.o) $(SDL_CPP:.cpp=.o))
LIBS := -lSceHttp_stub -lSceSsl_stub -lSceNet_stub -lSDL2 -lSceAudio_stub -lSceAudioIn_stub -lSceIofilemgr_stub -lSceTouch_stub -lSceHid_stub -lSceMotion_stub -lScePower_stub -lSceProcessmgr_stub -lvitaGL -lvitashark -lSceShaccCgExt -lSceShaccCg_stub_weak -ltaihen_stub -lmathneon \
        -lSceGxm_stub -lSceDisplay_stub -lSceCtrl_stub -lSceCommonDialog_stub -lSceIme_stub \
        -lSceAppMgr_stub -lSceAppUtil_stub -lSceSysmodule_stub -lSceKernelDmacMgr_stub -lz -lm

.DELETE_ON_ERROR:
.PHONY: vita vita-test
vita: $(OUT)/sanopendreas.vpk
AAC_STREAM := $(OUT)/shared/platform/pc/audio_stream.o
AAC_CC := $(CC)
AAC_FLAGS := FLAGS
include platform/pc/aac.mk
OBJECTS += $(AAC_OBJ)

$(OUT):
	mkdir -p $@

$(OUT)/shared/%.o: %.c platform/pc/sources.mk platform/vita/Makefile
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 -O2 -Wall -Wextra -Werror $(SHARED_FLAGS) -c $< -o $@

$(OUT)/shared/%.o: %.cpp platform/pc/sources.mk platform/vita/Makefile
	@mkdir -p $(dir $@)
	$(CXX) $(FLAGS) -std=gnu++17 $(SHARED_FLAGS) -c $< -o $@

$(OUT)/main.o: FLAGS += -Isrc -Iplatform/pc
$(OUT)/%.o: platform/vita/%.cpp platform/vita/Makefile | $(OUT)
	$(CXX) $(FLAGS) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@

$(OUT)/sanopendreas.elf: $(OBJECTS) platform/vita/metadata.ld
	$(CXX) -Wl,-q,--gc-sections,-Map,$(OUT)/sanopendreas.map -o $@ $(OBJECTS) -T platform/vita/metadata.ld -Wl,--start-group $(LIBS) -Wl,--end-group

$(OUT)/sanopendreas.velf: $(OUT)/sanopendreas.elf
	vita-elf-create -s $< $@

$(OUT)/eboot.bin: $(OUT)/sanopendreas.velf
	vita-make-fself -s -c $< $@

$(OUT)/param.sfo: platform/vita/Makefile | $(OUT)
	vita-mksfoex -s TITLE_ID=GTASD0001 -s APP_VER=00.01 "SanOpendreas Vita" $@

$(OUT)/sanopendreas.vpk: $(OUT)/param.sfo $(OUT)/eboot.bin
	vita-pack-vpk -s $< -b $(OUT)/eboot.bin $@

-include $(OBJECTS:.o=.d)

HOST_CXX ?= c++
$(OUT)/host_test: tools/tests/vita_base_test.cpp platform/vita/input.cpp platform/vita/renderer.cpp platform/vita/world.cpp platform/vita/world_pack.h platform/pc/assets/lowend.h platform/vita/runtime.h engine/input_bits.h platform/vita/Makefile | $(OUT)
	$(HOST_CXX) $(FLAGS) $(filter %.cpp,$^) -o $@ -lSDL2 -lGL -lz

vita-test: vita $(OUT)/host_test
	unzip -t $(OUT)/sanopendreas.vpk
	SDL_VIDEODRIVER=offscreen $(OUT)/host_test $(OUT)/preview.ppm

.PHONY: vita-world-test
vita-world-test: $(OUT)/host_test
	SDL_VIDEODRIVER=offscreen $< $(OUT)/preview.ppm $(OUT)/world.vw $(OUT)/world

include tools/omp.mk
$(OUT)/shared/src/multiplayer/session.o: build/mp/protocol.h

TLS_OUT := $(OUT)/tls
TLS_CC := $(CC)
TLS_CXX := $(CXX)
TLS_AR := $(VITASDK)/bin/arm-vita-eabi-ar
TLS_HANDHELD := 1
include tools/tls.mk
$(OUT)/sanopendreas.elf: $(TLS_LIB)
LIBS := $(TLS_LIB) $(LIBS)
