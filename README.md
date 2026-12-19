# Cylindrical Chess Engine

A chess engine written in C for my TIPE (CPGE MPI*), studying a chess variant where the board **wraps around horizontally** (the a-file and h-file are adjacent), and comparing it with a classical engine built on the same code.

## Repository layout

```
src/
  cylindrical_engine.c                 engine for the cylindrical variant (latest)
  classical_engine.c                   classical-rules engine (latest)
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

## Engine features

Alpha-beta search with iterative deepening, transposition table (Zobrist hashing), null-move pruning, late move reductions (LMR), tapered evaluation with piece-square tables, UCI protocol.

## Build

The engines build on Linux, macOS and Windows (MSYS2 / MinGW). With `make`:

```
make            # builds the three engines in src/ into bin/
make archive    # also builds the archived versions into bin/archive/
```

Or directly with gcc (add `.exe` to the output name on Windows):

```
gcc -O2 src/cylindrical_engine.c -o bin/cylindrical_engine -lm
gcc -O2 src/classical_engine.c -o bin/classical_engine -lm
```

`tools/simulate_match.py` expects the engines in `bin/` (`python3 tools/simulate_match.py`).

Matches against Stockfish were run with [cutechess-cli](https://github.com/cutechess/cutechess).
