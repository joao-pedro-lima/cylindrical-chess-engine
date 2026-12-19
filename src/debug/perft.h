#ifndef DEBUG_PERFT_H
#define DEBUG_PERFT_H

#include <stdint.h>
#include "core/types.h"

/* Number of legal positions at exactly `depth` plies (move generation test). */
uint64_t perft(GameState* state, int depth);

/* Prints perft results for depths 1..max_depth from a FEN position. */
void perft_divide(char* fen, int max_depth);

#endif // DEBUG_PERFT_H
