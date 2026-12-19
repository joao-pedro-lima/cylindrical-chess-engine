# Builds the engines on Linux, macOS and Windows (MSYS2 / MinGW).
#   make            build the three engines in src/ into bin/
#   make archive    also build the archived versions into bin/archive/
#   make clean      remove bin/

ifeq ($(origin CC),default)
CC      = gcc
endif
CFLAGS  ?= -O2 -Wall
LDLIBS  = -lm
# -Isrc lets sources write #include "core/types.h"
CPPFLAGS += -Isrc

ifeq ($(OS),Windows_NT)
EXE = .exe
endif

ENGINES  = cylindrical_engine classical_engine classical_engine_for_simulation
ARCHIVES = $(basename $(notdir $(wildcard archive/*.c)))

# Shared modules split out of the engines: every .c / .h in src/core/
CORE_SRC = $(wildcard src/core/*.c)
CORE_HDR = $(wildcard src/core/*.h)

# Sources of the engines that already use src/core/
CYLINDRICAL_SRC = src/cylindrical_engine.c $(CORE_SRC)

all: $(ENGINES:%=bin/%$(EXE))

archive: all $(ARCHIVES:%=bin/archive/%$(EXE))

# Multi-file engines: rebuilt when any of their sources or a core header changes
bin/cylindrical_engine$(EXE): $(CYLINDRICAL_SRC) $(CORE_HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

# Single-file engines (the classical ones, until they move onto src/core/)
bin/%$(EXE): src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< -o $@ $(LDLIBS)

bin/archive/%$(EXE): archive/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $< -o $@ $(LDLIBS)

clean:
	rm -rf bin

.PHONY: all archive clean
