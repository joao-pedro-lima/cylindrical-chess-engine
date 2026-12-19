#ifndef CORE_ZOBRIST_H
#define CORE_ZOBRIST_H

#include <stdint.h>        // uint64_t
#include "core/types.h"    // GameState

/* -----------------------------------------------------------------------
 * Zobrist hashing
 *
 * Idea: assign a random 64-bit key to each (piece, square) pair.
 * The position hash = XOR of all active keys.
 * Updated incrementally in O(1) on every move (XOR is self-inverse).
 * ----------------------------------------------------------------------- */

/* Random keys, defined in zobrist.c (extern = "defined elsewhere") */
extern uint64_t zobrist_pieces[12][64];     // one key per (piece index 0-11, square)
extern uint64_t zobrist_castling[4];        // white kingside, white queenside, black kingside, black queenside
extern uint64_t zobrist_white_to_move;      // XORed in when it is white to move
extern uint64_t zobrist_en_passant[8];      // one key per en passant file (0-7)

/* Fills the key tables (fixed seed → same keys on every run).
 * Does NOT clear the transposition table: call tt_clear() for that. */
void init_zobrist(void);

/* Computes the hash of a position from scratch.
 * Only used when a position is set up (init_game, load_fen);
 * during search the hash is updated incrementally in make_move(). */
uint64_t compute_hash(const GameState* state);

#endif // CORE_ZOBRIST_H
