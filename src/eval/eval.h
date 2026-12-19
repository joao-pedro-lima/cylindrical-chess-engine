#ifndef EVAL_EVAL_H
#define EVAL_EVAL_H

#include "core/types.h"    // GameState

/* Centipawn value of a piece (positive for white, negative for black).
 * Taken from the current variant's tables (eval/tables_*.c). */
int piece_value(char piece);

/* Game phase from the remaining material: 0 = opening/middlegame, 256 = endgame. */
int game_phase(GameState* state);

/* Static evaluation, from the side to move's point of view (Negamax convention). */
int evaluate_position(GameState* state);

#endif // EVAL_EVAL_H
