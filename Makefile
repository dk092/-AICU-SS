# Makefile ??main repo (aicu-ss) build entry for impl/ and tests/.
#
# This workspace is Windows without make; use tests/build.ps1 there (same suites,
# same flags, no make required). This Makefile is the portable/CI equivalent for
# Linux and any host that has GNU make.
#
#   make test     build and run every suite
#   make clean
#
# Include note: impl/seal/aicu_seal.h includes "aicu_witness_record.h" by bare name,
# resolved through -I specs. Never through a relative path, so vendored copies keep
# compiling unchanged where specs live in fw/specs or .vendor/specs.

CC       ?= cc
CFLAGS   ?= -std=c99 -Wall -Wextra -Werror -O2

IMPL     := impl
SPECS    := specs
TESTS    := tests

BINS     := $(TESTS)/test_sha256 $(TESTS)/test_seal $(TESTS)/test_bus_handler $(TESTS)/test_port

.PHONY: all test clean
all: $(BINS)

$(TESTS)/test_sha256: $(TESTS)/test_sha256.c $(IMPL)/crypto/sha256.c
	$(CC) $(CFLAGS) -I$(IMPL)/crypto $^ -o $@

$(TESTS)/test_seal: $(TESTS)/test_seal.c $(IMPL)/seal/aicu_seal.c $(IMPL)/seal/storage_file.c $(IMPL)/crypto/sha256.c
	$(CC) $(CFLAGS) -I$(IMPL)/seal -I$(IMPL)/crypto -I$(SPECS) $^ -o $@

$(TESTS)/test_bus_handler: $(TESTS)/test_bus_handler.c $(IMPL)/bus/aicu_bus_handler.c
	$(CC) $(CFLAGS) -I$(IMPL)/bus -I$(SPECS) $^ -o $@

$(TESTS)/test_port: $(TESTS)/test_port.c $(IMPL)/transport/aicu_port_mem.c
	$(CC) $(CFLAGS) -I$(IMPL)/transport $^ -o $@

test: all
	./$(TESTS)/test_sha256 $(SPECS)/kat/sha256-v1.txt
	./$(TESTS)/test_seal
	./$(TESTS)/test_bus_handler
	./$(TESTS)/test_port

clean:
	rm -f $(BINS) $(TESTS)/*.exe $(TESTS)/*.o
