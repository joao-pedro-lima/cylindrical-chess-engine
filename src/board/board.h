#ifndef BOARD_BOARD_H
#define BOARD_BOARD_H

#include "core/types.h"    // GameState, Move, Undo

/* -----------------------------------------------------------------------
 * Initialization / FEN loading
 * ----------------------------------------------------------------------- */

/* Sets up the standard starting position (white to move, all castling rights). */
void init_game(GameState* state);

/* Loads a position from a FEN string: pieces, side to move, castling rights,
 * en passant square. The move counters (last two FEN fields) are ignored. */
void load_fen(GameState* state, const char* fen);

/* Prints the board to the terminal (rank 8 at the top). */
void print_board(const GameState* state);

/* -----------------------------------------------------------------------
 * Make / Unmake
 *
 * make_move modifies the state in place and returns an Undo record.
 * unmake_move restores the state exactly (no copy of the whole board).
 * The Zobrist hash is updated incrementally (XOR on each change).
 * ----------------------------------------------------------------------- */

/* Plays a move on the state (no legality check) and returns what
 * unmake_move needs to restore the previous state. */
Undo make_move(GameState* state, Move move);

/* Undoes a move: must receive the same move and the Undo returned by
 * the matching make_move call. */
void unmake_move(GameState* state, Move move, Undo undo);

#endif // BOARD_BOARD_H