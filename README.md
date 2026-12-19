# Cylindrical Chess Engine

A chess engine written in C for my TIPE (CPGE MPI*), studying a chess variant where the board **wraps around horizontally** (the a-file and h-file are adjacent), and comparing it with a classical engine built on the same code.

## Repository layout

```
src/
  core/                                code shared by the engines (no variant, search or eval logic)
    types.h                            board constants, coordinate macros, Move, MoveList, GameState, Undo
    util.c / util.h                    piece helpers, move notation, rand64, wall-clock timer (only platform code)
    zobrist.c / zobrist.h              Zobrist keys and full hash computation
  cylindrical_engine.c                 engine for the cylindrical variant (latest), uses core/
  classical_engine.c                   classical-rules engine (latest), still a single file
  classical_engine_for_simulation.c    classical engine used as the opponent in tools/simulate_match.py
tools/
  simulate_match.py                    plays cylindrical vs classical engines over UCI
archive/                               earlier versions, kept to show the engine's progression
results/
  games/                               PGN files from matches against Stockfish at limited Elo
  screenshots/                         search-depth timings and match summaries
docs/
  notes.txt                            working notes
```

The engines are being split from single files into modules. `src/core/` is done and used by the cylindrical engine; board, move generation, evaluation, search and UCI code will follow into their own folders under `src/`, then the classical engines will move onto the same modules.

## Engine features

Alpha-beta search with iterative deepening, transposition table (Zobrist hashing), null-move pruning, late move reductions (LMR), tapered evaluation with piece-square tables, UCI protocol.

## Build

The engines build on Linux, macOS and Windows (MSYS2 / MinGW). With `make`:

```
make            # builds the three engines in src/ into bin/
make archive    # also builds the archived versions into bin/archive/
make clean      # removes bin/
```

Or directly with gcc (add `.exe` to the output name on Windows). The cylindrical engine is built together with the `core/` sources, and `-Isrc` lets the code write `#include "core/types.h"`:

```
gcc -O2 -Isrc src/cylindrical_engine.c src/core/*.c -o bin/cylindrical_engine -lm
gcc -O2 src/classical_engine.c -o bin/classical_engine -lm
```

`tools/simulate_match.py` expects the engines in `bin/` (`python3 tools/simulate_match.py`).

Matches against Stockfish were run with [cutechess-cli](https://github.com/cutechess/cutechess).
