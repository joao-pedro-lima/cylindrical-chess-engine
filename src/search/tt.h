#ifndef SEARCH_TT_H
#define SEARCH_TT_H

#include <stdbool.h>
#include <stdint.h>
#include "core/types.h"    // Move

/* -----------------------------------------------------------------------
 * Transposition table
 * ----------------------------------------------------------------------- */

#define TT_SIZE        1048576   // 2^20 entries — good memory/performance trade-off

// Kind of bound stored in the TT
typedef enum { EXACT, LOWER_BOUND, UPPER_BOUND } BoundType;

typedef struct {
    uint64_t  zobrist_key;
    int       depth;
    int       score;
    BoundType bound_type;
    int       move_from;
    int       move_to;
    char      move_promotion;
} TTEntry;

/* Clears every entry (new game). */
void tt_clear(void);

/* Looks up a position: returns true if the stored score can be reused;
 * also fills best_move with the stored move (for ordering) when there is one. */
bool tt_probe(uint64_t key, int depth, int alpha, int beta, int* found_score, Move* best_move);

/* Stores the result of a search. */
void tt_store(uint64_t key, int depth, int score, BoundType bound_type, Move best_move);

#endif // SEARCH_TT_H
