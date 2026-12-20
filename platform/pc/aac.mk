# Optional GPLv2+ FAAD2 decoder. Keep build variants and their flags separate.
MP_AAC ?= 0
AAC_DIR := $(or $(SDL_DIR),$(OUT))/aac
AAC_SOURCE := build/faad2-2.11.2
AAC_STAMP := $(AAC_DIR)/enabled-$(MP_AAC)
$(AAC_STAMP):
	@mkdir -p $(@D)
	@rm -f $(@D)/enabled-*
	@touch $@
$(AAC_STREAM): $(AAC_STAMP)
ifeq ($(MP_AAC),1)
$(AAC_SOURCE)/.ready: tools/multiplayer/aac_source.py
	python3 $< $(@D)
	@touch $@
$(AAC_STREAM): $(AAC_SOURCE)/.ready
$(AAC_STREAM): private $(AAC_FLAGS) += -DMP_AAC
AAC_MODULES := bits cfft common decoder drc drm_dec error filtbank hcr huffman ic_predict is lt_predict \
	mdct mp4 ms output pns ps_dec ps_syntax pulse rvlc sbr_dct sbr_dec sbr_e_nf sbr_fbt sbr_hfadj \
	sbr_hfgen sbr_huff sbr_qmf sbr_syntax sbr_tf_grid specrec ssr ssr_fb ssr_ipqf syntax tns
AAC_OBJ := $(addprefix $(AAC_DIR)/,$(addsuffix .o,$(AAC_MODULES)))
$(AAC_OBJ): $(AAC_DIR)/%.o: $(AAC_SOURCE)/.ready platform/pc/aac.mk
	@mkdir -p $(@D)
	$(AAC_CC) -O2 -std=gnu11 -ffunction-sections -fdata-sections -fno-strict-aliasing \
		-DHAVE_STDINT_H=1 -DHAVE_STRING_H=1 -DHAVE_STRINGS_H=1 -DHAVE_LRINTF=1 -DPACKAGE_VERSION='"2.11.2"' \
		-I$(AAC_SOURCE)/include -I$(AAC_SOURCE)/libfaad -c $(AAC_SOURCE)/libfaad/$*.c -o $@
endif
