#ifndef MOVEGEN_MOVEGEN_H
#define MOVEGEN_MOVEGEN_H

#include <stdbool.h>
#include "core/types.h"    // GameState, Move, MoveList

/* -----------------------------------------------------------------------
 * Move generation
 *
 * is_square_attacked and generate_pseudo_legal_moves depend on the variant:
 * they call the version in movegen/cylindrical.c or movegen/classical.c
 * according to g_variant (core/variant.h).
 * Everything else is shared (movegen/movegen_common.c).
 * ----------------------------------------------------------------------- */

/* Returns true if target_sq is attacked by attacker_color. */
bool is_square_attacked(const GameState* state, int target_sq, int attacker_color);

/* Generates all pseudo-legal moves (without checking whether the king is left in check). */
void generate_pseudo_legal_moves(GameState* state, MoveList* list);

/* Returns true if the king of color `color` is in check. */
bool is_king_in_check(GameState* state, int color);

/* Checks the squares and colours, then that the mover's king is not in check after the move.
 * Does NOT check that the piece can move like that: only safe for generated moves (known issue 1). */
bool is_legal(GameState* state, Move move);

/* Keeps only the legal moves of the list. */
void filter_legal_moves(GameState* state, MoveList* list);

/* Returns true if the side to move is checkmated. */
bool is_checkmate(GameState* state);

/* True if `move` is an en passant capture. */
bool is_en_passant(GameState* state, Move move);

/* True if `move` captures something (en passant included). */
bool is_capture_move(GameState* state, Move move);

#endif // MOVEGEN_MOVEGEN_H
