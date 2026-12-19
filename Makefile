BLOCKSDS ?= /opt/wonderful/thirdparty/blocksds/core

ifeq ($(wildcard $(BLOCKSDS)/sys/crts/ds_arm9.specs),)
IMAGE ?= skylyrac/blocksds:slim-v1.24.0
JOBS ?= 16
ASSETS ?= 1
DEBUG ?= 0
QUICKTEST ?= 0
CUTSKIPTEST ?= 0
MODE ?= ds
STORAGE ?= rom
EMU ?= melonds
.PHONY: all build build-ds build-dsi build-sd-ds build-sd-dsi build-quick single stage-sd sdcard sd dldi run run-ds run-sd run-sd-ds assets sync radio-sync radio-assets package-sd
.DEFAULT_GOAL := all
all: build
build build-ds build-dsi build-sd-ds build-sd-dsi build-quick single stage-sd sdcard sd dldi:
	@if [ "$(ASSETS)" != "0" ]; then $(MAKE) -f Makefile.blocksds nitrofs/.stamp; fi
	@docker run --rm --user "$$(id -u):$$(id -g)" -v "$(CURDIR):/work:Z" -w /work $(IMAGE) \
		make -f Makefile.blocksds -j$(JOBS) ASSETS=0 DEBUG=$(DEBUG) QUICKTEST=$(QUICKTEST) CUTSKIPTEST=$(CUTSKIPTEST) \
		MODE=$(MODE) STORAGE=$(STORAGE) ROM_OUT=$(ROM_OUT) $(if $(filter undefined,$(origin OPT)),,OPT='$(OPT)') $@
run: build-dsi
	@$(MAKE) -f tools/portable/Makefile build/asset_run
	build/asset_run dsi rom "$(EMU)"
run-ds: build-ds
	@$(MAKE) -f tools/portable/Makefile build/asset_run
	build/asset_run ds rom "$(EMU)"
run-sd: build-sd-dsi stage-sd
	@$(MAKE) -f tools/portable/Makefile build/asset_run
	build/asset_run dsi sd "$(EMU)"
run-sd-ds: build-sd-ds stage-sd
	@$(MAKE) -f tools/portable/Makefile build/asset_run
	build/asset_run ds sd "$(EMU)"
assets sync radio-sync radio-assets package-sd:
	@$(MAKE) -f Makefile.blocksds $@
else
include Makefile.blocksds
endif

.PHONY: vita vita-test vita-world-test
vita vita-test vita-world-test:
	$(MAKE) -f platform/vita/Makefile $@

.PHONY: vita-assets
vita-assets:
	$(MAKE) -f platform/pc/Makefile vita-assets

.PHONY: multiplayer-test
multiplayer-test: build/multiplayer-test
	$<

build/multiplayer-test: src/multiplayer/download.h src/multiplayer/download.inc build/mp/protocol.h src/multiplayer/scene.h src/multiplayer/hit.h src/multiplayer/rcon.h src/multiplayer/deferred.h platform/pc/mem/mem.cpp src/multiplayer/session.cpp src/multiplayer/session.h src/game/scm_menu.h tools/tests/multiplayer.cpp src/multiplayer/client.cpp src/multiplayer/client.h platform/pc/server_browser.h platform/pc/udp.cpp
	@mkdir -p build
	$(HOST_CXX_MP) -std=c++17 -Wall -Wextra -Werror -I. -Isrc -Iplatform/pc $(filter %.cpp,$^) -o $@
HOST_CXX_MP ?= c++
include tools/omp.mk

.PHONY: 3ds 3ds-test 3ds-benchmark 3ds-assets 3ds-stage 3ds-run
3ds 3ds-test 3ds-benchmark 3ds-assets 3ds-stage 3ds-run:
	$(MAKE) -f platform/3ds/Makefile $@
