#!/usr/bin/env bash
# Gauntlet: chess_engine (classical rules) against Stockfish at limited strength, with cutechess-cli.
#
# Usage (from anywhere):
#     tools/stockfish_match.sh                         # default levels below
#     tools/stockfish_match.sh 1500 1600 1700          # chosen Stockfish Elo levels
#     ROUNDS=5 TC=10+0.1 tools/stockfish_match.sh 1400 1800 2200   # quick check
#
# Settings (environment variables, defaults in brackets):
#     ROUNDS      [30]       openings per opponent; each is played twice, colors swapped
#                            -> 2 x ROUNDS games per Stockfish level
#     TC          [60+0.6]   Stockfish's UCI_Elo levels are calibrated at 60s+0.6s
#                            (CCRL 40/4 scale): shorter time controls skew the levels
#     CONCURRENCY [16]       games at the same time (tuned for a 24-core Core Ultra 9 275HX:
#                            1 busy engine per game, headroom left so clocks stay fair)
#     OPENINGS    [tools/openings.epd]   balanced openings (tools/make_openings.py)
#     PGN         [results/games/<date>_vs_stockfish_<elos>_<tc>.pgn]
#
# Stockfish plays classical chess, so the engine is started with "classical".
# Needs: make (builds bin/chess_engine), tools/cutechess/cutechess-cli, stockfish (apt install stockfish).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CUTECHESS="$ROOT/tools/cutechess/cutechess-cli"
STOCKFISH="$(command -v stockfish || echo /usr/games/stockfish)"
ENGINE="$ROOT/bin/chess_engine"

ROUNDS="${ROUNDS:-30}"
TC="${TC:-60+0.6}"
CONCURRENCY="${CONCURRENCY:-16}"
OPENINGS="${OPENINGS:-$ROOT/tools/openings.epd}"
if [ "$#" -gt 0 ]; then ELOS=("$@"); else ELOS=(1400 1500 1600 1700 1800 1900); fi

[ -x "$CUTECHESS" ] || { echo "cutechess-cli not found at $CUTECHESS" >&2; exit 1; }
[ -x "$STOCKFISH" ] || { echo "stockfish not found (sudo apt install stockfish)" >&2; exit 1; }
[ -f "$OPENINGS" ]  || { echo "no openings file $OPENINGS (python3 tools/make_openings.py)" >&2; exit 1; }
make -C "$ROOT" --no-print-directory bin/chess_engine

ELO_RANGE="${ELOS[0]}"; [ "${#ELOS[@]}" -gt 1 ] && ELO_RANGE="${ELOS[0]}-${ELOS[-1]}"
PGN="${PGN:-$ROOT/results/games/$(date +%F)_vs_stockfish_${ELO_RANGE}_${TC}.pgn}"
mkdir -p "$(dirname "$PGN")"

OPPONENTS=()
for elo in "${ELOS[@]}"; do
    OPPONENTS+=(-engine "cmd=$STOCKFISH" "name=SF$elo" proto=uci
                option.Threads=1 option.UCI_LimitStrength=true "option.UCI_Elo=$elo")
done

echo "chess_engine (classical) vs Stockfish ${ELOS[*]} | tc $TC | $((2 * ROUNDS)) games per level," \
     "$CONCURRENCY at a time | PGN: $PGN"
"$CUTECHESS" \
    -engine "cmd=$ENGINE" arg=classical name=MyEngine proto=uci \
    "${OPPONENTS[@]}" \
    -tournament gauntlet \
    -games 2 -rounds "$ROUNDS" -repeat \
    -openings "file=$OPENINGS" format=epd order=random \
    -each tc="$TC" \
    -resign movecount=5 score=1000 twosided=true \
    -draw movenumber=40 movecount=10 score=10 \
    -recover \
    -pgnout "$PGN" \
    -concurrency "$CONCURRENCY"
