# User-facing targets. The platform Makefiles also support binary-only builds.
SOURCE ?= game
PC_SOURCE ?= $(SOURCE)
.PHONY: help doctor check-game switch portmaster linux linux-lowend rpi openbsd run-linux nds dsi \
        linux-x86-lowend linux-aarch64-rpi pc-assets vita-assets vita vita-test \
        vita-world-test 3ds 3ds-stage 3ds-assets 3ds-test 3ds-benchmark 3ds-run clean distclean
help:
	@printf '%s\n' 'SanOpendreas | make -j4 TARGET [SOURCE=game] [ASSETS=0]' \
	  '  linux / run-linux     Build native Linux / build and launch' \
	  '  linux-lowend / rpi    Build i686 or AArch64 with the Low-End pack' \
	  '  openbsd               Build on OpenBSD with gmake' \
	  '  portmaster            Build ARM64 ZIP and stage the local ports/ tree' \
	  '  android               Build ARM64 APK (android-install / android-data via adb)' \
	  '  psp / psp-run         Build PSP free roam / stage and run in PPSSPP' \
	  '  switch                Build the Switch NRO for original game data' \
	  '  vita                  Prepare the VPK, world and game folder' \
	  '  3ds                   Prepare the SD card tree in build/3ds/sd/' \
	  '  nds / dsi             Build one ROM with embedded assets (BlocksDS)' \
	  '  pc-assets / vita-assets / 3ds-assets / psp-assets   Convert data only' \
	  '  doctor [TARGET=...]   Check game data and build dependencies' \
	  '  install / uninstall   Add or remove the Unix client in PREFIX/bin' \
	  '  PREFIX=/usr/local     Override with PREFIX=$$HOME/.local for one user' \
	  '  clean / distclean     Remove binaries / also remove generated data' \
	  '  ASSETS=0              Skip conversion and staging during builds' \
	  '  OMP_DOWNLOAD=0        Disable automatic open.mp downloads'
doctor:
	@python3 tools/build_support.py doctor "$(PC_SOURCE)" "$(TARGET)"
check-game:
	@python3 tools/build_support.py check "$(PC_SOURCE)"

ifneq ($(ASSETS),0)
linux openbsd switch ds-prepare: check-game
linux-lowend rpi portmaster: pc-assets
vita: vita-assets
psp: psp-assets
3ds: 3ds-stage
else
3ds:
	$(MAKE) -f platform/3ds/Makefile 3ds
endif

# Optional local Debian-style ARM64 sysroot for Clang cross builds.
ifneq ($(wildcard build/portmaster/sysroot/usr/lib/aarch64-linux-gnu/pkgconfig/sdl2.pc),)
PM_TARGETS := portmaster $(if $(filter portmaster,$(TARGET)),doctor)
$(PM_TARGETS): export RPI_SYSROOT ?= $(abspath build/portmaster/sysroot)
$(PM_TARGETS): export RPI_CC ?= clang --target=aarch64-linux-gnu --gcc-toolchain=$(RPI_SYSROOT)/usr
$(PM_TARGETS): export RPI_CXX ?= clang++ --target=aarch64-linux-gnu --gcc-toolchain=$(RPI_SYSROOT)/usr
$(PM_TARGETS): export RPI_LDFLAGS ?= -fuse-ld=lld
endif
portmaster:
	$(MAKE) -f platform/pc/Makefile SDL_PROFILE=portmaster linux
	python3 platform/portmaster/package.py
ifneq ($(ASSETS),0)
	sh platform/vita/stage.sh "$(PC_SOURCE)" build/portmaster/sd/ports/sanopendreas/game --update
	python3 tools/stage_files.py build build/portmaster/sd/ports/sanopendreas pc-lowend.pak
endif

ANDROID_HOME ?= $(HOME)/Android/Sdk
ADB ?= $(ANDROID_HOME)/platform-tools/adb
.PHONY: android android-install android-data
android:
	$(MAKE) -f platform/android/Makefile android
android-install: android
	"$(ADB)" install -r --no-incremental build/android/SanOpendreas.apk
android-data: check-game
	sh platform/vita/stage.sh "$(PC_SOURCE)" build/android/game --update
	"$(ADB)" push --sync build/android/game /sdcard/Android/data/org.sanopendreas.game/files/

PSPDEV ?= $(HOME)/pspdev
HOST_CXX ?= c++
PSP_GAME := build/psp/PSP/GAME/SanOpendreas
PPSSPP ?= ppsspp
PSP_MEMSTICK ?= $(or $(XDG_CONFIG_HOME),$(HOME)/.config)/ppsspp
PSP_INSTALL := $(PSP_MEMSTICK)/PSP/GAME/SanOpendreas
.PHONY: psp psp-assets psp-test psp-install psp-run
psp:
	@mkdir -p $(PSP_GAME)
	PATH="$(PSPDEV)/bin:$$PATH" PSPDEV="$(PSPDEV)" $(MAKE) -C build/psp -f ../../platform/psp/Makefile EBOOT.PBP
	cp build/psp/EBOOT.PBP $(PSP_GAME)/

psp-install: psp
	@mkdir -p "$(PSP_INSTALL)"
	@for name in EBOOT.PBP world.spw actors.spa world.dwld; do \
	    src="$(PSP_GAME)/$$name"; dst="$(PSP_INSTALL)/$$name"; \
	    if ! cmp -s "$$src" "$$dst"; then \
	        cp "$$src" "$$dst.tmp" && mv "$$dst.tmp" "$$dst" || exit 1; \
	    fi; \
	done
psp-run: psp-install
	"$(PPSSPP)" "$(PSP_INSTALL)/EBOOT.PBP"

build/psp/convert: platform/psp/convert.cpp platform/psp/pack.h platform/vita/world_pack.h platform/pc/assets/lowend.h src/game/world_area.h
	@mkdir -p build/psp
	$(HOST_CXX) -I. -std=c++17 -O2 -Wall -Wextra -Werror $< -lz -o $@

psp-assets: vita-assets build/psp/convert build/psp/actors_convert
	$(MAKE) -f tools/portable/Makefile build/asset_build web/resources.json
	build/asset_build --source "$(PC_SOURCE)" --output build/psp/collision-data --section world
	@mkdir -p $(PSP_GAME)
	@cmp -s build/psp/collision-data/data/world.dwld $(PSP_GAME)/world.dwld || cp build/psp/collision-data/data/world.dwld $(PSP_GAME)/world.dwld
	@if [ ! -f $(PSP_GAME)/world.spw ] || [ build/vita/world.vw -nt $(PSP_GAME)/world.spw ] || [ build/psp/convert -nt $(PSP_GAME)/world.spw ]; then \
	    build/psp/convert build/vita/world.vw $(PSP_GAME)/world.tmp && mv $(PSP_GAME)/world.tmp $(PSP_GAME)/world.spw; \
	else echo '[cache] $(PSP_GAME)/world.spw'; fi

	build/psp/actors_convert "$(PC_SOURCE)" $(PSP_GAME)/actors.tmp
	mv $(PSP_GAME)/actors.tmp $(PSP_GAME)/actors.spa

psp-test: psp-assets
	$(HOST_CXX) -I. -std=c++17 -O2 -Wall -Wextra -Werror -Isrc -Iplatform/pc -DSANOPENDREAS_PSP -ffunction-sections -Wl,--gc-sections src/game/collision.cpp platform/pc/mem/mem.cpp platform/pc/platform/log.cpp platform/psp/terrain.cpp src/game/pedmove_core.cpp platform/psp/world.cpp platform/psp/actors.cpp platform/psp/sound.cpp platform/psp/test.cpp -lz -o build/psp/host_test
	build/psp/host_test $(PSP_GAME)/world.spw $(PSP_GAME)/actors.spa $(PSP_GAME)/world.dwld

switch:
	$(MAKE) -f platform/switch/Makefile switch

linux-x86-lowend: linux-lowend
linux-aarch64-rpi: rpi
linux-lowend: PC_TARGET := linux-x86-lowend
rpi: PC_TARGET := linux-aarch64-rpi
linux openbsd linux-lowend rpi:
	@echo "[build] $@"
	$(MAKE) -f platform/pc/Makefile $(or $(PC_TARGET),$@)
run-linux: linux
	./build/linux/sanopendreas "$(PC_SOURCE)"

pc-assets: check-game
	$(MAKE) -f platform/pc/Makefile pc-assets PC_SOURCE="$(PC_SOURCE)"
vita-assets: pc-assets
	$(MAKE) -f platform/pc/Makefile build/vita/convert
	python3 tools/pack_world.py vita "$(PC_SOURCE)"
vita:
	@echo "[build] PS Vita"
	$(MAKE) -f platform/vita/Makefile vita
ifneq ($(ASSETS),0)
	@echo "[stage] build/vita/game"
	sh platform/vita/stage.sh "$(PC_SOURCE)" build/vita/game --update
endif
vita-test vita-world-test:
	$(MAKE) -f platform/vita/Makefile $@

# A custom WORLD is already converted and may live outside the build tree.
ifndef WORLD
3ds-stage 3ds-assets 3ds-run: vita-assets
endif
3ds-stage 3ds-run: check-game
3ds-stage 3ds-assets 3ds-run 3ds-test 3ds-benchmark:
	@echo "[build] $@"
	$(MAKE) -f platform/3ds/Makefile $@ SOURCE="$(PC_SOURCE)"

# Keep the legacy DS targets available. The new shortcuts require a local SDK.
.PHONY: ds-prepare
ds-prepare:
	@test -f "$(BLOCKSDS)/sys/crts/ds_arm9.specs" || { echo "Install BlocksDS or set BLOCKSDS"; exit 1; }
ifneq ($(ASSETS),0)
	$(MAKE) -f Makefile.blocksds SOURCE="$(PC_SOURCE)" CHECK_DS_INPUTS=1 nitrofs/data/world.dgx nitrofs/data/world.dids
else
	@test -f nitrofs/.stamp && test -f nitrofs/data/world.dwld || { echo "Build once with ASSETS=1 first"; exit 1; }
endif
nds dsi: ds-prepare
	$(MAKE) -f Makefile.blocksds ASSETS=0 $(if $(filter nds,$@),build-ds,build-dsi) SOURCE="$(PC_SOURCE)"

ifneq ($(filter clean distclean,$(MAKECMDGOALS)),)
ifneq ($(words $(MAKECMDGOALS)),1)
$(error Run cleanup separately from other targets)
endif
endif
clean distclean:
	@python3 tools/build_support.py $@

# Install only the Unix executable. Package builds need no game directory.
PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
INSTALL ?= install
INSTALL_PATH = $(DESTDIR)$(BINDIR)/sanopendreas
ifneq ($(filter install,$(MAKECMDGOALS)),)
UNIX_HOST := $(shell uname -s)
UNIX_ARCH := $(shell uname -m)
ifeq ($(UNIX_HOST),OpenBSD)
NATIVE_PROFILE := openbsd
else ifeq ($(UNIX_HOST),Linux)
NATIVE_PROFILE := linux
ifneq ($(filter aarch64 arm64,$(UNIX_ARCH)),)
NATIVE_PROFILE := linux-aarch64-rpi
else ifneq ($(filter i386 i486 i586 i686,$(UNIX_ARCH)),)
NATIVE_PROFILE := linux-x86-lowend
endif
endif
INSTALL_PROFILE := $(or $(TARGET),$(NATIVE_PROFILE))
ifeq ($(INSTALL_PROFILE),linux-lowend)
INSTALL_PROFILE := linux-x86-lowend
else ifeq ($(INSTALL_PROFILE),rpi)
INSTALL_PROFILE := linux-aarch64-rpi
endif
endif

.PHONY: install uninstall
install:
	@case "$(INSTALL_PROFILE)" in linux|linux-x86-lowend|linux-aarch64-rpi|openbsd) ;; \
	  *) echo "Choose TARGET=linux, linux-lowend, rpi or openbsd" >&2; exit 1;; esac
	$(MAKE) -f platform/pc/Makefile $(INSTALL_PROFILE)
	$(INSTALL) -d "$(DESTDIR)$(BINDIR)"
	$(INSTALL) -m 755 "build/$(INSTALL_PROFILE)/sanopendreas" "$(INSTALL_PATH)"

uninstall:
	@if test -f "$(INSTALL_PATH)" || test -L "$(INSTALL_PATH)"; then rm "$(INSTALL_PATH)"; fi

PSP_PARSERS := $(addprefix build/psp/host/,$(addsuffix .o,dff_mesh img txd ifp pedpath pedparse vehparse vehpack))
build/psp/host/%.o: tools/portable/%.c tools/portable/%.h
	@mkdir -p $(@D)
	$(CC) -std=c11 -O2 -Wall -Wextra -c $< -o $@
build/psp/actors_convert: platform/psp/actors_convert.cpp src/game/ped_reaction.h src/game/vehicle_handling.h platform/psp/sound.h src/game/shoulders.h platform/psp/actors.h platform/psp/world.h platform/psp/pack.h $(PSP_PARSERS)
	$(HOST_CXX) -I. -std=c++17 -O2 -Wall -Wextra -Werror $< $(PSP_PARSERS) -lz -o $@
