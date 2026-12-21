#include <stdio.h>           // printf (print_board)
#include <stdlib.h>          // abs (make_move)

#include "board/board.h"     // own header first: the 5 prototypes
#include "core/util.h"       // piece_color, piece_index, to_upper, to_lower, is_upper
#include "core/zobrist.h"    // zobrist_* tables (make_move), compute_hash (init_game, load_fen)
#include "eval/eval.h"       // piece_value (variant-specific, defined elsewhere)


/* -----------------------------------------------------------------------
 * Initialization / FEN loading
 * ----------------------------------------------------------------------- */

void init_game(GameState* state) {
    char start_position[64] = {
        'r','n','b','q','k','b','n','r',
        'p','p','p','p','p','p','p','p',
        '.','.','.','.','.','.','.','.',
        '.','.','.','.','.','.','.','.',
        '.','.','.','.','.','.','.','.',
        '.','.','.','.','.','.','.','.',
        'P','P','P','P','P','P','P','P',
        'R','N','B','Q','K','B','N','R'
    };

    for (int i = 0; i < 64; i++) state->board[i] = start_position[i];

    state->side_to_move     = 0;
    state->castle_white_kingside = state->castle_white_queenside = 1;
    state->castle_black_kingside = state->castle_black_queenside = 1;
    state->white_king_sq    = 60;  // e1
    state->black_king_sq    = 4;   // e8
    state->en_passant_sq = -1; // No en passant square at the start

    state->material_score = 0;
    for (int i = 0; i < 64; i++)
        state->material_score += piece_value(state->board[i]);
    state->hash = compute_hash(state);
}

void load_fen(GameState* state, const char* fen) {
    for (int i = 0; i < 64; i++) state->board[i] = '.';
    state->castle_white_kingside = state->castle_white_queenside = 0;
    state->castle_black_kingside = state->castle_black_queenside = 0;

    // 1. Pieces
    int sq_index = 0, pos = 0;
    while (fen[pos] && fen[pos] != ' ' && sq_index < 64) {
        if (fen[pos] >= '1' && fen[pos] <= '8')
            sq_index += fen[pos] - '0';
        else if (fen[pos] != '/')
            state->board[sq_index++] = fen[pos];
        pos++;
    }

    // 2. Side to move
    while (fen[pos] == ' ') pos++;
    state->side_to_move = (fen[pos] == 'w') ? 0 : 1;

    // 3. Castling rights
    while (fen[pos] && fen[pos] != ' ') pos++;
    while (fen[pos] == ' ') pos++;
    while (fen[pos] && fen[pos] != ' ') {
        if (fen[pos] == 'K') state->castle_white_kingside = 1;
        if (fen[pos] == 'Q') state->castle_white_queenside = 1;
        if (fen[pos] == 'k') state->castle_black_kingside = 1;
        if (fen[pos] == 'q') state->castle_black_queenside = 1;
        pos++;
    }
    // --- Part 4: en passant (e.g. "e3" or "-") ---
    while (fen[pos] == ' ') pos++;
    state->en_passant_sq = -1;
    if (fen[pos] && fen[pos] != '-' && fen[pos] >= 'a' && fen[pos] <= 'h') {
        int ep_col   = fen[pos]     - 'a';
        int ep_row = '8' - fen[pos + 1];
        state->en_passant_sq = SQUARE(ep_row, ep_col);
    }

    // Recompute the caches
    state->white_king_sq = state->black_king_sq = -1;
    state->material_score = 0;
    for (int sq_i = 0; sq_i < 64; sq_i++) {
        if (state->board[sq_i] == 'K') state->white_king_sq = sq_i;
        if (state->board[sq_i] == 'k') state->black_king_sq   = sq_i;
        state->material_score += piece_value(state->board[sq_i]);
    }

    state->hash = compute_hash(state);
}

void print_board(const GameState* state) {
    printf("  a b c d e f g h\n");
    for (int row = 0; row < 8; row++) {
        printf("%d ", 8 - row);
        for (int col = 0; col < 8; col++)
            printf("%c ", state->board[row * 8 + col]);
        printf("%d\n", 8 - row);
    }
    printf("  a b c d e f g h\n");
}

/* -----------------------------------------------------------------------
 * Make / Unmake
 *
 * make_move modifies the state in place and returns an Undo record.
 * unmake_move restores the state exactly (no copy of the whole board).
 * The Zobrist hash is updated incrementally (XOR on each change).
 * ----------------------------------------------------------------------- */
// Zobrist key of `piece` on `sq`, or 0 for an empty square (XOR with 0 changes nothing).
// Every piece lookup in make_move goes through it, so none can index zobrist_pieces with
// the -1 that piece_index returns for an empty square (known issue 2).
static uint64_t piece_key(char piece, int sq) {
    int idx = piece_index(piece);
    return (idx >= 0) ? zobrist_pieces[idx][sq] : 0;
}

Undo make_move(GameState* state, Move move) {
    Undo undo;
    char moved_piece = state->board[move.from];

    // Snapshot of everything that cannot be recomputed
    undo.captured_piece          = state->board[move.to];
    undo.castle_white_kingside   = state->castle_white_kingside;
    undo.castle_white_queenside  = state->castle_white_queenside;
    undo.castle_black_kingside   = state->castle_black_kingside;
    undo.castle_black_queenside  = state->castle_black_queenside;
    undo.white_king_sq           = state->white_king_sq;
    undo.black_king_sq           = state->black_king_sq;
    undo.material_score          = state->material_score;
    undo.castle_rook_from        = -1;
    undo.castle_rook_to = -1;
    undo.castle_rook_piece       = EMPTY;
    undo.hash                    = state->hash;
    undo.prev_en_passant_sq      = state->en_passant_sq; // Save the en passant square before the move
    undo.ep_captured_pawn_sq     = -1; // Initialize the square of the pawn captured en passant (if applicable)


    uint64_t new_hash = state->hash;

    // Incremental hash update (each XOR is self-inverse)
    new_hash ^= zobrist_white_to_move;

    // Castling rights BEFORE the change
    if (state->castle_white_kingside) new_hash ^= zobrist_castling[0];
    if (state->castle_white_queenside) new_hash ^= zobrist_castling[1];
    if (state->castle_black_kingside) new_hash ^= zobrist_castling[2];
    if (state->castle_black_queenside) new_hash ^= zobrist_castling[3];
    if (state->en_passant_sq != -1) new_hash ^= zobrist_en_passant[COL_OF(state->en_passant_sq)];
    // Remove the piece from its origin square
    new_hash ^= piece_key(moved_piece, move.from);

    // Capture
    if (undo.captured_piece != EMPTY) {
        new_hash ^= piece_key(undo.captured_piece, move.to);
        state->material_score -= piece_value(undo.captured_piece);
    }


    // TODO(bug 18): trusts that a pawn of the other side is there. With a FEN whose en passant square has no
    // such pawn behind it, this removes whatever is on that square (or nothing), and unmake_move then puts
    // a pawn there that was never on the board. With piece_key the hash stays right, but the board does not.
    if ((moved_piece == 'P' || moved_piece == 'p')
        && undo.captured_piece == EMPTY
        && move.to == state->en_passant_sq
        && COL_OF(move.to) != COL_OF(move.from))
        {
        int pawn_sq  = move.to + ((moved_piece == 'P') ? 8 : -8);
        char captured_pawn = state->board[pawn_sq];
        undo.ep_captured_pawn_sq = pawn_sq;
        new_hash ^= piece_key(captured_pawn, pawn_sq);
        state->material_score -= piece_value(captured_pawn);
        state->board[pawn_sq] = EMPTY;
    }

    // Place the piece on the destination square
    new_hash ^= piece_key(moved_piece, move.to);

    char final_piece = moved_piece;
    if (move.promotion) {
        final_piece = (piece_color(moved_piece) == 0)
                       ? to_upper(move.promotion)
                       : to_lower(move.promotion);
        new_hash ^= piece_key(moved_piece, move.to);
        new_hash ^= piece_key(final_piece, move.to);
        state->material_score += piece_value(final_piece) - piece_value(moved_piece);
    }

    // Update castling rights if a key piece moves
    if (moved_piece == 'K') state->castle_white_kingside = state->castle_white_queenside = 0;
    if (moved_piece == 'k') state->castle_black_kingside = state->castle_black_queenside = 0;
    if (moved_piece == 'R') {
        if (move.from == 63) state->castle_white_kingside = 0;
        if (move.from == 56) state->castle_white_queenside = 0;
    }
    if (moved_piece == 'r') {
        if (move.from == 7)    state->castle_black_kingside = 0;
        if (move.from == 0)    state->castle_black_queenside = 0;
    }
    if (undo.captured_piece == 'R') {
        if (move.to == 63) state->castle_white_kingside = 0;
        if (move.to == 56) state->castle_white_queenside = 0;
    }
    if (undo.captured_piece == 'r') {
        if (move.to == 7) state->castle_black_kingside = 0;
        if (move.to == 0) state->castle_black_queenside = 0;
    }

    // Castling: also move the rook
    // TODO(bug 18): trusts that the rook is on its corner. With a FEN that gives a castling right but has no
    // rook there (and cylindrical.c does not check it, nor is_legal for outside moves), castle_rook_piece is
    // EMPTY and this "moves" an empty square: the king castles without a rook (or a piece on the corner that
    // is not a rook is moved). With piece_key the hash stays right, but the board does not.
    if (moved_piece == 'K' && move.from == 60 && abs(move.to - move.from) == 2) {
        if (move.to == 62) { undo.castle_rook_from = 63; undo.castle_rook_to = 61; }
        else                 { undo.castle_rook_from = 56; undo.castle_rook_to = 59; }
    }
    if (moved_piece == 'k' && move.from == 4 && abs(move.to - move.from) == 2) {
        if (move.to == 6)    { undo.castle_rook_from = 7;        undo.castle_rook_to = 5;           }
        else{ undo.castle_rook_from = 0;        undo.castle_rook_to = 3;           }
    }
    if (undo.castle_rook_from != -1) {
        undo.castle_rook_piece = state->board[undo.castle_rook_from];
        new_hash ^= piece_key(undo.castle_rook_piece, undo.castle_rook_from);
        new_hash ^= piece_key(undo.castle_rook_piece, undo.castle_rook_to);
        state->board[undo.castle_rook_to] = undo.castle_rook_piece;
        state->board[undo.castle_rook_from]         = EMPTY;
    }

    // Castling rights AFTER the change
    if (state->castle_white_kingside) new_hash ^= zobrist_castling[0];
    if (state->castle_white_queenside) new_hash ^= zobrist_castling[1];
    if (state->castle_black_kingside) new_hash ^= zobrist_castling[2];
    if (state->castle_black_queenside) new_hash ^= zobrist_castling[3];

    if (moved_piece == 'K') state->white_king_sq = move.to;
    if (moved_piece == 'k') state->black_king_sq = move.to;

    state->board[move.to]      = final_piece;
    state->board[move.from] = EMPTY;

    state->en_passant_sq = -1;
    if ((moved_piece == 'P' || moved_piece == 'p') && abs(move.to - move.from) == 16) {
        state->en_passant_sq = (move.from + move.to) / 2;
        new_hash ^= zobrist_en_passant[COL_OF(state->en_passant_sq)];
    }

    state->hash  = new_hash;
    state->side_to_move ^= 1;

    return undo;
}

void unmake_move(GameState* state, Move move, Undo undo) {
    char from_piece;
    if (move.promotion)
        from_piece = is_upper(state->board[move.to]) ? 'P' : 'p';
    else
        from_piece = state->board[move.to];

    state->board[move.from] = from_piece;
    state->board[move.to]      = undo.captured_piece;

    if (undo.castle_rook_from != -1) {
        state->board[undo.castle_rook_from]         = undo.castle_rook_piece;
        state->board[undo.castle_rook_to] = EMPTY;
    }
    // Put back the pawn captured en passant
    if (undo.ep_captured_pawn_sq >= 0) {
        char restored_pawn = (from_piece == 'P') ? 'p' : 'P';
        state->board[undo.ep_captured_pawn_sq] = restored_pawn;
    }

    state->castle_white_kingside = undo.castle_white_kingside;
    state->castle_white_queenside = undo.castle_white_queenside;
    state->castle_black_kingside = undo.castle_black_kingside;
    state->castle_black_queenside = undo.castle_black_queenside;
    state->white_king_sq    = undo.white_king_sq;
    state->black_king_sq    = undo.black_king_sq;
    state->material_score   = undo.material_score;
    state->hash             = undo.hash;
    state->side_to_move    ^= 1;
    state->en_passant_sq = undo.prev_en_passant_sq;
}
