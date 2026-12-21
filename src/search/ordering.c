#include <stdlib.h>    // abs

#include "search/ordering.h"
#include "eval/eval.h"    // piece_value (MVV-LVA)
#include "movegen/movegen.h"    // is_en_passant

/* -----------------------------------------------------------------------
 * Move ordering
 *
 * Order: TT move > MVV-LVA captures > killer moves > history
 * Good ordering shrinks the search tree considerably.
 * ----------------------------------------------------------------------- */

static int move_order_score(GameState* state, Move move, int depth, SearchInfo* info, Move tt_best_move)
{
    if (tt_best_move.from == move.from && tt_best_move.to == move.to
        && tt_best_move.promotion == move.promotion)
        return 100000;

    char captured_piece = state->board[move.to];
    char moved_piece    = state->board[move.from];

    if (captured_piece != EMPTY || is_en_passant(state, move)) {
        int victim_val    = captured_piece == EMPTY ? 100 : abs(piece_value(captured_piece));
        int attacker_val = abs(piece_value(moved_piece));
        return 10000 + victim_val * 10 - attacker_val / 10;
    }

    if (depth < MAX_DEPTH) {
        if (info->killer_moves[depth][0].from == move.from &&
            info->killer_moves[depth][0].to          == move.to) return 9000;
        if (info->killer_moves[depth][1].from == move.from &&
            info->killer_moves[depth][1].to          == move.to) return 8000;
    }

    // TODO(bug 14): history only grows (+= depth * depth per cutoff, never capped, scaled or aged during a search), so a quiet move can pass 8000-10000 and even 100000 and be sorted above killers, captures or the TT move, breaking the order above.
    return info->history[move.from][move.to];
}

// Selection sort (short list, zero allocation)
void sort_moves(GameState* state, MoveList* list, int depth, SearchInfo* info, Move tt_best_move)
{
    for (int i = 0; i < list->count - 1; i++) {
        int best_idx   = i;
        int best_score = move_order_score(state, list->moves[i], depth, info, tt_best_move);
        for (int j = i + 1; j < list->count; j++) {
            int score = move_order_score(state, list->moves[j], depth, info, tt_best_move);
            if (score > best_score) { best_score = score; best_idx = j; }
        }
        if (best_idx != i) {
            Move tmp               = list->moves[i];
            list->moves[i]         = list->moves[best_idx];
            list->moves[best_idx] = tmp;
        }
    }
}
