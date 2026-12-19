#ifndef MOVEGEN_VARIANTS_H
#define MOVEGEN_VARIANTS_H

#include <stdbool.h>
#include "core/types.h"    // GameState, MoveList

/* -----------------------------------------------------------------------
 * The variant-specific halves of move generation (private to movegen/).
 * Everything else calls is_square_attacked / generate_pseudo_legal_moves
 * (movegen.h), which pick the right version from g_variant.
 * ----------------------------------------------------------------------- */

/* movegen/cylindrical.c */
bool cylindrical_is_square_attacked(const GameState* state, int target_sq, int attacker_color);
void cylindrical_generate_pseudo_legal_moves(GameState* state, MoveList* list);

/* movegen/classical.c */
bool classical_is_square_attacked(const GameState* state, int target_sq, int attacker_color);
void classical_generate_pseudo_legal_moves(GameState* state, MoveList* list);

#endif // MOVEGEN_VARIANTS_H
