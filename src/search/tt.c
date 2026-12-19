#include <string.h>    // memset

#include "search/tt.h"

static TTEntry transposition_table[TT_SIZE];

/* -----------------------------------------------------------------------
 * Transposition table
 * ----------------------------------------------------------------------- */

void tt_clear(void) {
    memset(transposition_table, 0, sizeof(transposition_table));
}

bool tt_probe(uint64_t key, int depth, int alpha, int beta, int* found_score, Move* best_move){
    TTEntry entry = transposition_table[key % TT_SIZE];

    if (entry.zobrist_key == key && entry.move_from >= 0) {
        *best_move = (Move){entry.move_from, entry.move_to, entry.move_promotion};
    }

    if (entry.zobrist_key == key && entry.depth >= depth) {
        if (entry.bound_type == EXACT)                               { *found_score = entry.score; return true; }
        if (entry.bound_type == LOWER_BOUND && entry.score >= beta)  { *found_score = entry.score; return true; }
        if (entry.bound_type == UPPER_BOUND && entry.score <= alpha) { *found_score = entry.score; return true; }
    }
    return false;
}

void tt_store(uint64_t key, int depth, int score, BoundType bound_type, Move best_move){
    if (best_move.from < 0) {
        // No move to store, so we can avoid overwriting an entry that has a valid move
        return;
    }
    int index      = key % TT_SIZE;
    TTEntry* e     = &transposition_table[index];

    // Replace if empty, same position, or deeper search
    if (e->zobrist_key == 0 || e->zobrist_key == key || depth >= e->depth) {
        e->zobrist_key = key;
        e->depth       = depth;
        e->score       = score;
        e->bound_type  = bound_type;
        e->move_from = best_move.from;
        e->move_to     = best_move.to;
        e->move_promotion = best_move.promotion;
    }
}
