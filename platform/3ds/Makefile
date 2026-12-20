# Run from the repository root.
DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM
export PATH := $(DEVKITARM)/bin:$(DEVKITPRO)/tools/bin:$(PATH)
CTR := $(DEVKITPRO)/libctru
PORT := $(DEVKITPRO)/portlibs/3ds
OUT := build/3ds
APP := $(OUT)/sanopendreas
CXX := arm-none-eabi-g++
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
FLAGS := $(ARCH) -O2 -mword-relocations -ffunction-sections -fdata-sections -D__3DS__ -MMD -MP
OBJ := $(addprefix $(OUT)/,main.o game.o collision.o entities.o sound.o gpu.o world.o input.o shader.o client.o session.o udp.o)
include platform/pc/sources.mk
SHARED := $(filter-out platform/pc/collision_source.cpp src/multiplayer/%.cpp,$(SDL_CPP))
SHARED_C := $(filter-out platform/pc/world_view.c,$(SDL_C))
OBJ += $(addprefix $(OUT)/shared/,$(SHARED:.cpp=.o) $(SHARED_C:.c=.o))
FLAGS += -Isrc -Iplatform/pc -Iplatform/3ds/compat
LIBS := -L$(CTR)/lib -lcitro3d -lctru
WORLD ?= build/vita/world.vw

# Prefer devkitPro's 3ds-zlib. Gentoo also caches the upstream source locally.
ZLIB_ARCHIVE ?= $(lastword $(sort $(wildcard /var/cache/distfiles/zlib-*.tar.xz)))
ifneq ($(wildcard $(PORT)/lib/libz.a),)
LIBS += -L$(PORT)/lib -lz
ZINC := -isystem $(PORT)/include
else
ZDIR := $(OUT)/zlib
ZINC := -I$(ZDIR)
OBJ += $(addprefix $(ZDIR)/,adler32.o crc32.o inflate.o inftrees.o inffast.o uncompr.o zutil.o)
$(ZDIR)/.source: $(ZLIB_ARCHIVE)
	@test -f "$(ZLIB_ARCHIVE)" || { echo 'Install 3ds-zlib or set ZLIB_ARCHIVE to a zlib source tarball'; exit 1; }
	@mkdir -p $(ZDIR)
	tar -xf "$(ZLIB_ARCHIVE)" --strip-components=1 -C $(ZDIR)
	@touch $@
$(ZDIR)/%.o: $(ZDIR)/.source
	arm-none-eabi-gcc $(FLAGS) -c $(ZDIR)/$*.c -o $@
$(OUT)/world.o $(OUT)/shared/platform/pc/assets/lowend.o: $(ZDIR)/.source
endif

.DEFAULT_GOAL := 3ds
.PHONY: 3ds 3ds-test 3ds-assets 3ds-stage
HOST_CXX ?= c++
CTR_TEX ?= 64
ifneq ($(CTR_TEX),64)
ifneq ($(CTR_TEX),128)
$(error CTR_TEX must be 64 or 128)
endif
endif
CTR_WORLD := $(OUT)/world-$(CTR_TEX).ctr
3ds-assets: $(CTR_WORLD)
$(OUT)/ctr_world: tools/portable/ctr_world.cpp platform/3ds/pack.h platform/vita/world_pack.h platform/pc/assets/lowend.h | $(OUT)
	$(HOST_CXX) -O2 -std=c++17 -Wall -Wextra -Werror -I. $< -lz -o $@
$(CTR_WORLD): $(WORLD) $(OUT)/ctr_world
	@set -e; tmp="$@.$$$$.tmp"; trap 'rm -f "$$tmp"' EXIT; $(OUT)/ctr_world "$<" "$$tmp" $(CTR_TEX); mv "$$tmp" "$@"

3ds: $(APP).3dsx
AAC_STREAM := $(OUT)/shared/platform/pc/audio_stream.o
AAC_CC := arm-none-eabi-gcc $(FLAGS)
AAC_FLAGS := FLAGS
include platform/pc/aac.mk
OBJ += $(AAC_OBJ)
.PHONY: 3ds-benchmark
3ds-benchmark: $(APP)-benchmark.3dsx
$(OUT)/benchmark.o: platform/3ds/main.cpp platform/3ds/Makefile | $(OUT)
	$(CXX) $(FLAGS) -DCTR_BENCHMARK -std=gnu++17 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -I. -isystem $(CTR)/include $(ZINC) -c $< -o $@
$(APP)-benchmark.elf: $(OUT)/benchmark.o $(filter-out $(OUT)/main.o,$(OBJ))
	$(CXX) $(ARCH) -specs=3dsx.specs -Wl,--gc-sections,-Map,$(@:.elf=.map) $^ $(LIBS) -lm -o $@
$(APP)-benchmark.3dsx: $(APP)-benchmark.elf $(APP).smdh
	3dsxtool $< $@ --smdh=$(APP).smdh
-include $(OUT)/benchmark.d
$(OUT):
	mkdir -p $@
vpath %.cpp platform/3ds platform/vita src/multiplayer
$(OUT)/%.o: %.cpp platform/3ds/Makefile | $(OUT)
	$(CXX) $(FLAGS) -std=gnu++17 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -I. -isystem $(CTR)/include $(ZINC) -c $< -o $@
$(OUT)/shader.o: platform/3ds/world.v.pica | $(OUT)
	picasso -o $(OUT)/shader.shbin $<
	cd $(OUT) && arm-none-eabi-objcopy -I binary -O elf32-littlearm -B arm --set-section-alignment .data=4 shader.shbin shader.o
$(APP).elf: $(OBJ)
	$(CXX) $(ARCH) -specs=3dsx.specs -Wl,--gc-sections,-Map,$(APP).map $^ $(LIBS) -lm -o $@
	arm-none-eabi-size $@
$(APP).smdh: platform/3ds/Makefile | $(OUT)
	smdhtool --create "SanOpendreas" "3DS Free Roam" "SanOpendreas" $(CTR)/default_icon.png $@
$(APP).3dsx: $(APP).elf $(APP).smdh
	3dsxtool $< $@ --smdh=$(APP).smdh
3ds-test: 3ds
	$(HOST_CXX) -std=c++17 -Wall -Wextra -Werror -I. tools/tests/ctr_visibility.cpp -o $(OUT)/visibility_test
	$(OUT)/visibility_test
	3dsxdump $(APP).3dsx $(OUT)/dump.bin
3ds-stage: 3ds 3ds-assets
	python3 platform/3ds/stage.py "$(SOURCE)" $(OUT)/sd/3ds/sanopendreas/game \
		$(APP).3dsx "$(CTR_WORLD)" "$(DS_DATA)/data/world.dwld"
-include $(wildcard $(OBJ:.o=.d))

include tools/omp.mk
$(OUT)/session.o: build/mp/protocol.h
$(OUT)/udp.o: platform/pc/udp.cpp platform/3ds/Makefile | $(OUT)
	$(CXX) $(FLAGS) -std=gnu++17 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -I. -isystem $(CTR)/include -c $< -o $@

# Keep the emulator's SD card and settings separate from the user's profile.
AZAHAR := $(if $(wildcard $(OUT)/azahar/run),$(abspath $(OUT)/azahar/run),azahar)
EMU := $(abspath $(OUT)/azahar)
.PHONY: 3ds-run
3ds-run: 3ds 3ds-assets
	mkdir -p "$(EMU)/data/azahar-emu/sdmc/3ds/sanopendreas"
	python3 platform/3ds/stage.py "$(SOURCE)" "$(EMU)/data/azahar-emu/sdmc/3ds/sanopendreas/game"
	cp $(CTR_WORLD) "$(EMU)/data/azahar-emu/sdmc/3ds/sanopendreas/world.ctr"
	cp -u $(DS_DATA)/data/world.dwld "$(EMU)/data/azahar-emu/sdmc/3ds/sanopendreas/"
	XDG_DATA_HOME="$(EMU)/data" XDG_CONFIG_HOME="$(EMU)/config" XDG_CACHE_HOME="$(EMU)/cache" \
	LIBGL_ALWAYS_SOFTWARE=$${LIBGL_ALWAYS_SOFTWARE:-1} LP_NUM_THREADS=$${LP_NUM_THREADS:-3} \
	"$(AZAHAR)" -w "$(abspath $(APP).3dsx)"

# Keep collision and rendered placements on the same 1.0 data revision.
# An explicit DS_DATA still selects an existing matching collision pack.
ifndef DS_DATA
DS_DATA := $(OUT)/collision
.PHONY: 3ds-collision
3ds-stage 3ds-run: 3ds-collision
3ds-collision:
	$(MAKE) -f tools/portable/Makefile build/asset_build web/resources.json
	build/asset_build --source "$(SOURCE)" --output "$(DS_DATA)" --section world
endif
SOURCE ?= game
$(OUT)/shared/%.o: %.c platform/3ds/Makefile
	@mkdir -p $(dir $@)
	arm-none-eabi-gcc $(FLAGS) -std=gnu11 -Wall -Wextra -Werror -I. $(ZINC) -c $< -o $@

$(OUT)/shared/%.o: %.cpp platform/3ds/Makefile
	@mkdir -p $(dir $@)
	$(CXX) $(FLAGS) -std=gnu++17 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -I. -isystem $(CTR)/include -c $< -o $@

TLS_OUT := $(OUT)/tls
TLS_CC := arm-none-eabi-gcc
TLS_CXX := $(CXX)
TLS_AR := arm-none-eabi-ar
TLS_FLAGS := $(ARCH) -mword-relocations -D__3DS__ -isystem $(CTR)/include
TLS_HANDHELD := 1
include tools/tls.mk
$(APP).elf $(APP)-benchmark.elf: $(TLS_LIB)
