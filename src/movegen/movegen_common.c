#include "movegen/movegen.h"
#include "movegen/variants.h"   // cylindrical_* / classical_*
#include "core/variant.h"      // g_variant
#include "board/board.h"     // make_move, unmake_move
#include "core/util.h"

/* -----------------------------------------------------------------------
 * Variant dispatch
 * ----------------------------------------------------------------------- */

bool is_square_attacked(const GameState* state, int target_sq, int attacker_color) {
    if (g_variant == VARIANT_CLASSICAL)
        return classical_is_square_attacked(state, target_sq, attacker_color);
    return cylindrical_is_square_attacked(state, target_sq, attacker_color);
}

void generate_pseudo_legal_moves(GameState* state, MoveList* list) {
    if (g_variant == VARIANT_CLASSICAL)
        classical_generate_pseudo_legal_moves(state, list);
    else
        cylindrical_generate_pseudo_legal_moves(state, list);
}

/* -----------------------------------------------------------------------
 * Check detection
 * ----------------------------------------------------------------------- */

bool is_king_in_check(GameState* state, int color) {
    int king_sq = (color == 0) ? state->white_king_sq : state->black_king_sq;
    return king_sq >= 0 && is_square_attacked(state, king_sq, 1 - color);
}

/* -----------------------------------------------------------------------
 * Move validation
 * ----------------------------------------------------------------------- */


bool is_legal(GameState* state, Move move) {
    
    if (move.from < 0 || move.from >= 64 || 
        move.to < 0     || move.to >= 64) return false;
    if (move.from == move.to) return false;
    char piece = state->board[move.from];
    if (piece == EMPTY || piece_color(piece) != state->side_to_move) return false;
    if (piece_color(state->board[move.to]) == state->side_to_move) return false;

    
    int color = piece_color(piece);
    Undo undo = make_move(state, move);
    bool ok = !is_king_in_check(state, color);
    unmake_move(state, move, undo);
    return ok;
}

/* -----------------------------------------------------------------------
 * Legal move filtering
 * ----------------------------------------------------------------------- */

void filter_legal_moves(GameState* state, MoveList* list) {
    int nb = 0;
    for (int i = 0; i < list->count; i++)
        if (is_legal(state, list->moves[i]))
            list->moves[nb++] = list->moves[i];
    list->count = nb;
}

bool is_checkmate(GameState* state) {
    if (!is_king_in_check(state, state->side_to_move)) return false;
    MoveList list;
    generate_pseudo_legal_moves(state, &list);
    filter_legal_moves(state, &list);
    return list.count == 0;
}


/* -----------------------------------------------------------------------
 * Capture helpers
 * ----------------------------------------------------------------------- */

bool is_en_passant(GameState* state, Move move) {
    char piece = state->board[move.from];
    return (piece == 'P' || piece == 'p')
        && move.to == state->en_passant_sq
        && state->board[move.to] == EMPTY
        && COL_OF(move.from) != COL_OF(move.to);
}

bool is_capture_move(GameState* state, Move move) {
    return state->board[move.to] != EMPTY || is_en_passant(state, move);
}
