# Builds the engines on Linux, macOS and Windows (MSYS2 / MinGW).
#   make            build the three engines in src/ into bin/
#   make archive    also build the archived versions into bin/archive/
#   make clean      remove bin/

ifeq ($(origin CC),default)
CC      = gcc
endif
CFLAGS  ?= -O2 -Wall
LDLIBS  = -lm

ifeq ($(OS),Windows_NT)
EXE = .exe
endif

ENGINES  = cylindrical_engine classical_engine classical_engine_for_simulation
ARCHIVES = $(basename $(notdir $(wildcard archive/*.c)))

all: $(ENGINES:%=bin/%$(EXE))

archive: all $(ARCHIVES:%=bin/archive/%$(EXE))

bin/%$(EXE): src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $< -o $@ $(LDLIBS)

bin/archive/%$(EXE): archive/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $< -o $@ $(LDLIBS)

clean:
	rm -rf bin

.PHONY: all archive clean
