# Cylindrical Chess Engine

A chess engine written in C for my TIPE (CPGE MPI*), studying a chess variant where the board **wraps around horizontally** (the a-file and h-file are adjacent), and comparing it with a classical engine built on the same code.

## Play against it on Lichess

The engine plays on Lichess as **[jpl_bot](https://lichess.org/@/jpl_bot)**. Lichess has no cylindrical variant, so the bot plays classical chess. It accepts standard games, casual or rated, from 1+0 to 30+20, plus correspondence and unlimited games. Setup: [deploy/lichess/](deploy/lichess/README.md).

## Repository layout

```
src/
  main.c                               entry point: picks the variant, starts the UCI loop
  core/                                basic types, helpers, Zobrist keys, current variant
  board/                               board state: setup, FEN, make/unmake
  movegen/                             move generation: cylindrical.c (wrap-around) and classical.c
  eval/                                static evaluation: tables_cylindrical.c and tables_classical.c
  search/                              transposition table, move ordering, alpha-beta search
  uci/                                 UCI protocol
  debug/                               perft and the terminal game / puzzle modes
  classical_engine_for_simulation.c    single-file opponent used by tools/simulate_match.py
tools/
  simulate_match.py                    plays cylindrical vs classical engines over UCI
  stockfish_match.sh                   gauntlet against Stockfish at limited Elo (cutechess-cli)
  make_openings.py                     builds openings.epd, the balanced starting positions for matches
  openings.epd                         300 short, balanced openings (8 plies each)
deploy/lichess/                        running the engine as a Lichess bot (config, VM setup, service)
archive/                               earlier versions, kept to show the engine's progression
results/
  games/                               PGN files from matches against Stockfish at limited Elo
  screenshots/                         search-depth timings and match summaries
docs/
  notes.txt                            working notes
```

One engine plays both variants: the board geometry (`movegen/`) and the evaluation tables (`eval/`) are the only variant-specific code, and the variant is chosen at run time.

## Engine features

Alpha-beta search with iterative deepening, transposition table (Zobrist hashing), null-move pruning, late move reductions (LMR), tapered evaluation with piece-square tables, UCI protocol.

## Build

The engine builds on Linux, macOS and Windows (MSYS2 / MinGW). With `make`:

```
make            # builds bin/chess_engine and bin/classical_engine_for_simulation
make archive    # also builds the archived versions into bin/archive/
make clean      # removes bin/
```

Or directly with gcc (add `.exe` to the output name on Windows); `-Isrc` lets the code write `#include "core/types.h"`:

```
gcc -O2 -Isrc src/main.c src/*/*.c -o bin/chess_engine -lm
```

## Choosing the variant

The engine plays the cylindrical variant by default.

```
bin/chess_engine               # cylindrical (wrap-around)
bin/chess_engine classical     # classical chess
```

From a UCI GUI (cutechess, Arena…), set the `Variant` option instead:
`setoption name Variant value classical` or `setoption name Variant value cylindrical`.
With cutechess-cli: `-engine cmd=bin/chess_engine arg=classical` or `option.Variant=classical`.

`tools/simulate_match.py` expects the engines in `bin/` (`python3 tools/simulate_match.py`).

## Matches against Stockfish

Matches are run with [cutechess-cli](https://github.com/cutechess/cutechess) (expected in `tools/cutechess/`) and Stockfish at limited strength (`UCI_LimitStrength`, `UCI_Elo`). The engine plays the classical variant there.

```
tools/stockfish_match.sh                        # Stockfish 1400 to 1900, 60 games per level
tools/stockfish_match.sh 1600 1700 1800         # chosen levels
ROUNDS=5 TC=10+0.1 tools/stockfish_match.sh 1500 # quick check
```

- The default time control is 60s+0.6s, the one Stockfish's `UCI_Elo` levels are calibrated at: shorter controls skew the levels.
- The engine is deterministic, so every game starts from a different opening of `tools/openings.epd`, and each opening is played twice with colors swapped.
- `python3 tools/make_openings.py [count] [output]` rebuilds the openings: random moves among Stockfish's 5 best for 8 plies, kept only if Stockfish finds the position balanced (within 60 centipawns).
- The PGN goes to `results/games/<date>_vs_stockfish_<levels>_<tc>.pgn`.
