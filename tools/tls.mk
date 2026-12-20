ifneq ($(TLS_BUILD),1)
# The parent makefile supplies the target compilers, flags and output directory.
TLS_SRC := build/tls/mbedtls-3.6.8
TLS_LIB := $(TLS_OUT)/libdownload.a
export TLS_DOWNLOAD
$(TLS_SRC)/.ready: tools/multiplayer/tls_source.py
	python3 $< source
build/tls/roots.h: tools/multiplayer/tls_source.py
	python3 $< roots
$(TLS_LIB): $(TLS_SRC)/.ready $(if $(TLS_HANDHELD),build/tls/roots.h) tools/tls.mk src/multiplayer/tls_config.h src/multiplayer/tls.cpp src/multiplayer/tls.h
	+$(MAKE) -f tools/tls.mk TLS_BUILD=1 TLS_OUT="$(TLS_OUT)" CC="$(TLS_CC)" CXX="$(TLS_CXX)" AR="$(TLS_AR)" TARGET_FLAGS="$(TLS_FLAGS)" $(TLS_LIB)

else
TLS_SRC := build/tls/mbedtls-3.6.8
TLS_LIB := $(TLS_OUT)/libdownload.a
# Source discovery happens only after extraction.
TLS_C := $(wildcard $(TLS_SRC)/library/*.c)
TLS_OBJ := $(patsubst $(TLS_SRC)/library/%.c,$(TLS_OUT)/%.o,$(TLS_C))
TLS_INC := -I. -I$(TLS_SRC)/include -DMBEDTLS_USER_CONFIG_FILE='"src/multiplayer/tls_config.h"' -Os -ffunction-sections -fdata-sections
$(TLS_OUT)/%.o: $(TLS_SRC)/library/%.c src/multiplayer/tls_config.h tools/tls.mk
	@mkdir -p $(@D)
	@$(CC) $(TARGET_FLAGS) $(TLS_INC) -std=gnu11 -c $< -o $@
$(TLS_OUT)/download_tls.o: src/multiplayer/tls.cpp src/multiplayer/tls.h src/multiplayer/tls_config.h tools/tls.mk $(wildcard build/tls/roots.h)
	@mkdir -p $(@D)
	$(CXX) $(TARGET_FLAGS) $(TLS_INC) -std=gnu++17 -fno-exceptions -fno-rtti -Wall -Wextra -Werror -c $< -o $@
$(TLS_LIB): $(TLS_OBJ) $(TLS_OUT)/download_tls.o
	@$(AR) rcs $@ $(TLS_OBJ) $(TLS_OUT)/download_tls.o
endif
