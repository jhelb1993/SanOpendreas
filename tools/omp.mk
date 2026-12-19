OMP_DOWNLOAD ?= 1
ifeq ($(origin OMP_RAKNET),undefined)
OMP_RAKNET := ../open.mp/lib/RakNet/SAMPRakNet.cpp
OMP_SOURCE_FLAGS := --auto $(if $(filter 0,$(OMP_DOWNLOAD)),--offline)
endif
.PHONY: check-omp-tables
build/mp/protocol.h: tools/omp_protocol.py check-omp-tables
	@mkdir -p $(@D)
	@set -e; out=$@.$$$$; trap 'rm -f "$$out"' EXIT; \
	python3 $< "$(OMP_RAKNET)" $(OMP_SOURCE_FLAGS) > "$$out"; \
	cmp -s "$$out" $@ || mv "$$out" $@
