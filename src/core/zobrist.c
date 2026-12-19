#include <stdlib.h>          // srand

#include "core/zobrist.h"    // own header: the tables' extern declarations + prototypes
#include "core/util.h"       // rand64, piece_index

/* The key tables (declared extern in zobrist.h, defined once here) */
uint64_t zobrist_pieces[12][64];
uint64_t zobrist_castling[4];
uint64_t zobrist_white_to_move;
uint64_t zobrist_en_passant[8];

void init_zobrist(void) {
    srand(12345);  // fixed seed → reproducible games

    for (int piece = 0; piece < 12; ++piece) {
        for (int square = 0; square < 64; ++square) {
            zobrist_pieces[piece][square] = (rand64() << 32) | rand64();
        }
    }
    for (int i = 0; i < 4; ++i) {
        zobrist_castling[i] = (rand64() << 32) | rand64();
    }
    zobrist_white_to_move = (rand64() << 32) | rand64();
    for (int file = 0; file < 8; ++file) {
        zobrist_en_passant[file] = (rand64() << 32) | rand64();
    }
}

// Full computation from scratch (only used when a position is set up)
uint64_t compute_hash(const GameState* state) {
    uint64_t hash = 0;

    for (int sq_index = 0; sq_index < 64; sq_index++) {
        int idx = piece_index(state->board[sq_index]);
        if (idx >= 0) hash ^= zobrist_pieces[idx][sq_index];
    }

    // Castling rights and side to move are part of the position
    if (state->castle_white_kingside) hash ^= zobrist_castling[0];
    if (state->castle_white_queenside) hash ^= zobrist_castling[1];
    if (state->castle_black_kingside) hash ^= zobrist_castling[2];
    if (state->castle_black_queenside) hash ^= zobrist_castling[3];

    if (state->side_to_move == 0) hash ^= zobrist_white_to_move;
    if (state->en_passant_sq != -1) hash ^= zobrist_en_passant[COL_OF(state->en_passant_sq)];

    return hash;
}
