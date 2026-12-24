CC ?= cc
CXX ?= g++
WINCXX ?= clang++
ifeq ($(OS),Windows_NT)
WINCC ?= cc
else
WINCC ?= x86_64-w64-mingw32-gcc
endif
CFLAGS := -std=c11 -O2 -Wall -Wextra -Werror -I.
include platform/pc/sources.mk
SDL_CPP += platform/pc/udp.cpp
SDL_PROFILE ?= linux
SDL_DIR := build/$(SDL_PROFILE)
SDL_CC := $(CC)
SDL_CXX := $(CXX)
SDL_PKG_CONFIG ?= pkg-config
SDL_CXX_LIB := -lstdc++
ifeq ($(SDL_PROFILE),openbsd)
ifneq ($(shell uname -s),OpenBSD)
$(error Build the openbsd profile on an OpenBSD host)
endif
ifeq ($(origin CXX),default)
SDL_CXX := c++
endif
SDL_CXX_LIB := -lc++ -lc++abi
SDL_FLAGS := -I/usr/local/include -I/usr/X11R6/include
SDL_LDFLAGS := -L/usr/local/lib -L/usr/X11R6/lib
else ifeq ($(SDL_PROFILE),linux-x86-lowend)
SDL_FLAGS := -m32 -march=i686 -mtune=generic -D_FILE_OFFSET_BITS=64 -DPC_DEFAULT_LOWEND
else ifneq ($(filter linux-aarch64-rpi portmaster,$(SDL_PROFILE)),)
ifeq ($(shell uname -m),aarch64)
RPI_CC ?= $(CC)
RPI_CXX ?= $(CXX)
else
RPI_CC ?= aarch64-linux-gnu-gcc
RPI_CXX ?= aarch64-linux-gnu-g++
endif
SDL_CC := $(RPI_CC)
SDL_CXX := $(RPI_CXX)
SDL_FLAGS := -march=armv8-a -mtune=cortex-a53 -DPC_DEFAULT_LOWEND
ifeq ($(SDL_PROFILE),portmaster)
SDL_FLAGS += -DPC_PORTMASTER
endif
SDL_LDFLAGS := $(RPI_LDFLAGS)
ifneq ($(RPI_SYSROOT),)
SDL_FLAGS += --sysroot=$(RPI_SYSROOT)
SDL_PKG_CONFIG := PKG_CONFIG_SYSROOT_DIR=$(RPI_SYSROOT) PKG_CONFIG_LIBDIR=$(RPI_SYSROOT)/usr/lib/aarch64-linux-gnu/pkgconfig:$(RPI_SYSROOT)/usr/share/pkgconfig pkg-config
endif
endif
SDL_CPP_OBJ := $(patsubst %.cpp,$(SDL_DIR)/%.o,$(SDL_CPP))
WIN_CPP_OBJ := $(patsubst %.cpp,build/windows/%.o,$(SHARED_CPP))
HEADERS := platform/pc/assets/lowend.h engine/world_memory.h engine/original_world.h engine/clock.h engine/input_bits.h \
	platform/pc/world_view.h platform/pc/input_bridge.h platform/pc/assets/anim_source.h \
	platform/pc/platform/files.h platform/pc/platform/input.h \
	platform/pc/game_state_bridge.h src/platform/files.h \
	src/platform/input.h src/platform/anim_source.h src/platform/frame_clock.h \
	src/platform/uptime.h src/platform/log.h src/game/anim.h \
	src/game/anim_clip.h src/game/animstore.h src/game/skeleton.h src/game/pedanim.h src/game/scriptanim.h \
	src/game/pad.h src/game/pedmove_core.h src/game/zones.h \
	src/game/text/gxt.h src/mem/mem.h \
	src/game/pedmove_internal.h src/game/trig.h engine/types.h \
	platform/pc/backend/math.h platform/pc/backend/animation.h platform/pc/mem/budget.h \
	tools/portable/gamefiles.h tools/portable/img.h tools/portable/ide.h \
	tools/portable/ipl.h tools/portable/worldplan.h tools/portable/dff_mesh.h \
	tools/portable/txd.h tools/portable/ifp.h

.PHONY: linux windows
linux: $(SDL_DIR)/sanopendreas
AAC_STREAM := $(SDL_DIR)/platform/pc/audio_stream.o
AAC_CC := $(SDL_CC) $(SDL_FLAGS)
AAC_FLAGS := CPPFLAGS
include platform/pc/aac.mk
SDL_CPP_OBJ += $(AAC_OBJ)
.PHONY: linux-x86-lowend linux-aarch64-rpi openbsd
linux-x86-lowend linux-aarch64-rpi openbsd:
	+$(MAKE) -f platform/pc/Makefile SDL_PROFILE=$@ build/$@/sanopendreas
windows: build/windows/sanopendreas.exe

$(SDL_DIR)/%.o: %.cpp $(HEADERS)
	@mkdir -p $(dir $@)
	$(SDL_CXX) $(SDL_FLAGS) $(CPPFLAGS) -std=c++17 -O2 -Wall -Wextra -Werror -fno-rtti -fno-exceptions \
		-I. -Isrc -Iplatform/pc -MMD -MP -c $< -o $@

build/windows/%.o: %.cpp $(HEADERS)
	@mkdir -p $(dir $@)
	$(WINCXX) --target=x86_64-w64-mingw32 -std=c++17 -O2 -Wall -Wextra -Werror \
		-fno-rtti -fno-exceptions -I. -Isrc -Iplatform/pc -MMD -MP -c $< -o $@

$(SDL_DIR)/sanopendreas: platform/pc/controller_sdl.h $(SDL_C) $(HEADERS) platform/pc/main_sdl.c $(SDL_CPP_OBJ)
	$(SDL_CC) $(SDL_FLAGS) $(CFLAGS) $(shell $(SDL_PKG_CONFIG) --cflags sdl2 gl) \
		-DPC_PROFILE='"$(SDL_PROFILE)"' $(SDL_C) platform/pc/main_sdl.c $(SDL_CPP_OBJ) -o $@ \
		$(SDL_LDFLAGS) $(shell $(SDL_PKG_CONFIG) --libs sdl2 gl) $(TLS_LIB) $(SDL_CXX_LIB) -pthread -lz -lm

$(SDL_DIR)/pc_environment_test: $(SDL_C) $(HEADERS) tools/tests/pc_environment_test.c $(SDL_CPP_OBJ)
	$(SDL_CC) $(SDL_FLAGS) $(CFLAGS) $(shell $(SDL_PKG_CONFIG) --cflags sdl2 gl) \
		$(SDL_C) tools/tests/pc_environment_test.c $(SDL_CPP_OBJ) -o $@ \
		$(SDL_LDFLAGS) $(shell $(SDL_PKG_CONFIG) --libs sdl2 gl) $(TLS_LIB) $(SDL_CXX_LIB) -pthread -lz -lm

build/windows/sanopendreas.exe: $(COMMON) $(HEADERS) platform/pc/main_windows.c $(WIN_CPP_OBJ)
	$(WINCC) $(CFLAGS) $(COMMON) platform/pc/main_windows.c \
		$(WIN_CPP_OBJ) \
		-o $@ -lopengl32 -lgdi32 -luser32 -lm

-include $(SDL_CPP_OBJ:.o=.d) $(WIN_CPP_OBJ:.o=.d)

$(SDL_DIR)/platform/pc/audio_stream.o $(SDL_DIR)/platform/pc/directory.o $(SDL_DIR)/platform/pc/frontend.o $(SDL_DIR)/platform/pc/audio.o $(SDL_DIR)/tools/tests/pc_walk_test.o: CPPFLAGS += $(shell $(SDL_PKG_CONFIG) --cflags sdl2 gl)
ifeq ($(MP_AAC),1)
$(SDL_DIR)/mp_radio_test: private SDL_FLAGS += -DMP_AAC
endif
$(SDL_DIR)/mp_radio_test: tools/tests/mp_radio_test.cpp $(SDL_DIR)/platform/pc/audio_stream.o $(AAC_OBJ)
	$(SDL_CXX) $(SDL_FLAGS) -I. -std=c++17 -Wall -Wextra -Werror $(shell $(SDL_PKG_CONFIG) --cflags sdl2) \
		$^ -o $@ $(SDL_LDFLAGS) $(shell $(SDL_PKG_CONFIG) --libs sdl2) -lm

$(SDL_DIR)/pc_walk_test: $(SDL_C) $(HEADERS) $(SDL_CPP_OBJ) $(SDL_DIR)/tools/tests/pc_walk_test.o
	$(SDL_CC) $(SDL_FLAGS) $(CFLAGS) $(shell $(SDL_PKG_CONFIG) --cflags sdl2 gl) \
		$(SDL_C) $(SDL_CPP_OBJ) $(SDL_DIR)/tools/tests/pc_walk_test.o -o $@ \
		$(SDL_LDFLAGS) $(shell $(SDL_PKG_CONFIG) --libs sdl2 gl) $(TLS_LIB) $(SDL_CXX_LIB) -pthread -lz -lm
-include $(SDL_DIR)/tools/tests/pc_walk_test.d

# Always run the converter on the build host, including for Pi cross builds.
PC_CONVERTER := tools/portable/pc_lowend.c $(filter-out tools/portable/mpeg_video.c tools/portable/pedpack.c tools/portable/pedscm.c tools/portable/pedpath.c tools/portable/pedparse.c platform/pc/world_view.c tools/portable/vehparse.c tools/portable/vehpack.c,$(SDL_C))
build/pc_lowend: $(PC_CONVERTER) $(HEADERS) platform/pc/assets/lowend.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(PC_CONVERTER) -o $@ -lz -lm

PC_SOURCE ?= game
.PHONY: pc-assets
pc-assets: export PC_INPUT := $(value PC_SOURCE)
pc-assets: build/pc_lowend
	python3 tools/pack_world.py pc "$$PC_INPUT"

# Host-only second stage reuses the validated PC geometry and texture cache.
build/vita/convert: tools/portable/vita_world.c $(filter-out tools/portable/pc_lowend.c,$(PC_CONVERTER)) platform/vita/world_pack.h $(HEADERS)
	@mkdir -p build/vita
	$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ -lz -lm

.PHONY: vita-assets
vita-assets: pc-assets build/vita/convert
	python3 tools/pack_world.py vita "$(PC_SOURCE)"

include tools/omp.mk
$(SDL_DIR)/src/multiplayer/session.o: build/mp/protocol.h

TLS_OUT := $(SDL_DIR)/tls
TLS_CC := $(SDL_CC)
TLS_CXX := $(SDL_CXX)
TLS_AR := $(if $(filter linux-aarch64-rpi portmaster,$(SDL_PROFILE)),$(if $(findstring clang,$(SDL_CC)),llvm-ar,$(patsubst %gcc,%ar,$(SDL_CC))),$(AR))
TLS_FLAGS := $(SDL_FLAGS)
include tools/tls.mk
$(SDL_DIR)/sanopendreas $(SDL_DIR)/pc_environment_test $(SDL_DIR)/pc_walk_test: $(TLS_LIB)
