# Builds the engines on Linux, macOS and Windows (MSYS2 / MinGW).
#   make            build bin/chess_engine (both variants) and the simulation opponent
#   make archive    also build the archived versions into bin/archive/
#   make clean      remove bin/

ifeq ($(origin CC),default)
CC      = gcc
endif
# -flto (link-time optimization) lets gcc inline small helpers such as piece_color across
# .c files: about 18 % faster on a fixed-depth search, with the same moves and node counts.
CFLAGS  ?= -O2 -Wall -flto
LDLIBS  = -lm
# -Isrc lets sources write #include "core/types.h"
CPPFLAGS += -Isrc

ifeq ($(OS),Windows_NT)
EXE = .exe
endif

ENGINES  = chess_engine classical_engine_for_simulation
ARCHIVES = $(basename $(notdir $(wildcard archive/*.c)))

# The engine: every module, both variants included (chosen at run time)
ENGINE_SRC = $(wildcard src/main.c src/*/*.c)
MODULE_HDR = $(wildcard src/*/*.h)

all: $(ENGINES:%=bin/%$(EXE))

archive: all $(ARCHIVES:%=bin/archive/%$(EXE))

# Rebuilt when any module source or header changes
bin/chess_engine$(EXE): $(ENGINE_SRC) $(MODULE_HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

# Single-file engines (classical_engine_for_simulation, the opponent of tools/simulate_match.py)
bin/%$(EXE): src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< -o $@ $(LDLIBS)

bin/archive/%$(EXE): archive/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $< -o $@ $(LDLIBS)

clean:
	rm -rf bin

.PHONY: all archive clean
