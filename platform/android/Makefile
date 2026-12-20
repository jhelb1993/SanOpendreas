.DEFAULT_GOAL := android
OUT := build/android
ANDROID_HOME ?= $(HOME)/Android/Sdk
ANDROID_NDK_HOME ?= $(ANDROID_HOME)/ndk/28.2.13676358
BIN := $(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/linux-x86_64/bin
CC := $(BIN)/aarch64-linux-android24-clang
CXX := $(CC)++
SDL_SOURCE := $(OUT)/SDL2-2.32.10
GL_REV := afa2a3466a91b6e84c284e95e7586107c4cbd869
GL_SOURCE := $(OUT)/gl4es-$(GL_REV)
RUNTIME := $(OUT)/runtime
LIBS := $(RUNTIME)/libs
CMAKE := $(ANDROID_HOME)/cmake/3.22.1/bin/cmake
FLAGS := -fPIC -O2 -Wall -Wextra -ffunction-sections -fdata-sections -MMD -MP -I. -Isrc -Iplatform/pc -isystem $(SDL_SOURCE)/include -isystem $(GL_SOURCE)/include
include platform/pc/sources.mk
include tools/omp.mk
SDL_C += platform/pc/main_sdl.c
SDL_CPP += platform/pc/udp.cpp platform/android/touch.cpp
OBJECTS := $(addprefix $(OUT)/obj/,$(SDL_C:.c=.o) $(SDL_CPP:.cpp=.o))
$(OUT)/obj/src/multiplayer/session.o: build/mp/protocol.h
TLS_OUT := $(OUT)/tls
TLS_CC := $(CC)
TLS_CXX := $(CXX)
TLS_AR := $(BIN)/llvm-ar
TLS_FLAGS := -fPIC
TLS_HANDHELD := 1
include tools/tls.mk
AAC_STREAM := $(OUT)/obj/platform/pc/audio_stream.o
AAC_CC := $(CC) -fPIC
AAC_FLAGS := CPPFLAGS
include platform/pc/aac.mk
$(OUT)/sources.ready: platform/android/sources.sh
	sh $< $(OUT) $(GL_REV)
	touch $@
$(RUNTIME)/ready: $(OUT)/sources.ready platform/android/CMakeLists.txt
	$(CMAKE) -S platform/android -B $(RUNTIME) -G Ninja -DCMAKE_TOOLCHAIN_FILE=$(ANDROID_NDK_HOME)/build/cmake/android.toolchain.cmake -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 -DCMAKE_BUILD_TYPE=Release -DSDL_SOURCE=$(abspath $(SDL_SOURCE)) -DGL_SOURCE=$(abspath $(GL_SOURCE))
	$(CMAKE) --build $(RUNTIME) -j4 --target SDL2 GL
	touch $@
$(OUT)/obj/%.o: %.cpp platform/android/Makefile $(OUT)/sources.ready
	@mkdir -p $(@D)
	@echo "[android] $<"
	@$(CXX) $(FLAGS) $(CPPFLAGS) -std=gnu++17 -fno-exceptions -fno-rtti -c $< -o $@
$(OUT)/obj/%.o: %.c platform/android/Makefile $(OUT)/sources.ready
	@mkdir -p $(@D)
	@echo "[android] $<"
	@$(CC) $(FLAGS) $(CPPFLAGS) -DPC_PROFILE='"android"' -std=gnu11 -c $< -o $@
$(LIBS)/libmain.so: $(OBJECTS) $(AAC_OBJ) $(TLS_LIB) $(RUNTIME)/ready
	$(CXX) -shared -static-libstdc++ -Wl,--no-undefined,--gc-sections,-soname,libmain.so -o $@ $(OBJECTS) $(AAC_OBJ) $(TLS_LIB) -L$(LIBS) -lSDL2 -lGL -landroid -llog -lz -lm
-include $(OBJECTS:.o=.d)

.PHONY: android
android: $(OUT)/SanOpendreas.apk
$(OUT)/SanOpendreas.apk: $(LIBS)/libmain.so platform/android/package.sh platform/android/AndroidManifest.xml $(wildcard platform/android/*.java)
	ANDROID_HOME="$(ANDROID_HOME)" sh platform/android/package.sh "$(SDL_SOURCE)" "$(GL_SOURCE)" "$(BIN)"
