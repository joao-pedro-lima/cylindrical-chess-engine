#ifndef CORE_TYPES_H
#define CORE_TYPES_H

#include <stdint.h>    // uint64_t
#include <stdbool.h>   // bool (used by almost every file that includes this one)

/* -----------------------------------------------------------------------
 * Board constants and coordinate macros
 * ----------------------------------------------------------------------- */

#define EMPTY      '.'
#define MAX_DEPTH  100
#define MAX_MOVES  256

// Square index 0-63: row 0 is rank 8 (black's side), col 0 is the a-file, so a8 = 0 and h1 = 63
#define SQUARE(row, col)  ((row) * 8 + (col))
#define ROW_OF(index)     ((index) / 8)
#define COL_OF(index)     ((index) % 8)

/* -----------------------------------------------------------------------
 * Core types
 * ----------------------------------------------------------------------- */

typedef struct {
    int  from;
    int  to;
    char promotion;  // piece to promote to, '\0' if none: 'Q', 'R', 'B', 'N' from movegen for white,
                     // lowercase for black; string_to_move keeps the typed case (make_move fixes it)
} Move;

typedef struct {
    Move moves[MAX_MOVES];
    int  count;
} MoveList;

typedef struct {
    char     board[64];               // Board representation (8x8), EMPTY for an empty square
    int      side_to_move;            // 0 for white, 1 for black
    int      castle_white_kingside;
    int      castle_white_queenside;
    int      castle_black_kingside;
    int      castle_black_queenside;
    int      white_king_sq;           // Cached king positions (avoids scanning the board)
    int      black_king_sq;
    int      material_score;          // Sum of piece_value() over the board: white minus black (updated on every move)
    int      en_passant_sq;           // Square index for en passant target (-1 if none)
    uint64_t hash;                    // Current Zobrist hash (updated incrementally)
} GameState;

// Everything needed to undo a move (make/unmake)
typedef struct {
    char     captured_piece;          // Piece captured (EMPTY if none)
    int      castle_white_kingside;
    int      castle_white_queenside;
    int      castle_black_kingside;
    int      castle_black_queenside;
    int      white_king_sq;
    int      black_king_sq;
    int      material_score;
    int      castle_rook_from;        // Rook's original square for castling (-1 if not castling)
    int      castle_rook_to;          // Rook's destination square for castling (-1 if not castling)
    char     castle_rook_piece;       // Rook moved by castling ('R' or 'r', EMPTY if not castling)
    int      prev_en_passant_sq;      // En passant square before the move (-1 if not available)
    int      ep_captured_pawn_sq;     // Square of the pawn captured en passant (-1 if none)
    uint64_t hash;                    // Zobrist hash before the move (for O(1) restore)
} Undo;

#endif // CORE_TYPES_H
