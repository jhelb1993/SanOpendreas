OMP_RAKNET ?= ../open.mp/lib/RakNet/SAMPRakNet.cpp
.PHONY: check-omp-tables
build/mp/protocol.h: tools/omp_protocol.py check-omp-tables
	@mkdir -p $(@D)
	@set -e; out=$@.$$$$; trap 'rm -f "$$out"' EXIT; \
	if test -f "$(OMP_RAKNET)"; then python3 $< "$(OMP_RAKNET)" > "$$out"; \
	else echo '// Query-only build' > "$$out"; fi; \
	cmp -s "$$out" $@ || mv "$$out" $@
