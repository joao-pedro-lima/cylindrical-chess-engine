#ifndef SEARCH_ORDERING_H
#define SEARCH_ORDERING_H

#include "core/types.h"    // GameState, Move, MoveList, MAX_DEPTH

/* -----------------------------------------------------------------------
 * Move ordering heuristics
 * ----------------------------------------------------------------------- */

typedef struct {
    Move killer_moves[MAX_DEPTH][2];
    int  history[64][64];
} SearchInfo;

/* Sorts the list so the most promising moves come first:
 * TT move > MVV-LVA captures > killer moves > history. */
void sort_moves(GameState* state, MoveList* list, int depth, SearchInfo* info, Move tt_best_move);

#endif // SEARCH_ORDERING_H
