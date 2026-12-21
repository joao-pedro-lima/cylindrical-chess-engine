/* Move generation for the CLASSICAL variant: normal board, no wrap-around. */

#include <stdlib.h>              // abs

#include "movegen/movegen.h"
#include "movegen/variants.h"   // own prototypes
#include "core/util.h"

/* -----------------------------------------------------------------------
 * Attack detection
 * ----------------------------------------------------------------------- */

// Returns true if target_sq is attacked by attacker_color
bool classical_is_square_attacked(const GameState* state, int target_sq, int attacker_color) {
    int target_row = ROW_OF(target_sq);
    int target_col  = COL_OF(target_sq);

    // Pawns
    char pawn = (attacker_color == 0) ? 'P' : 'p';
    int  dir  = (attacker_color == 0) ? -1     :  1;
    int  pawn_row = target_row - dir;
    if (pawn_row >= 0 && pawn_row < 8) {
        if (target_col > 0 && state->board[SQUARE(pawn_row, target_col - 1)] == pawn) return true;
        if (target_col < 7 && state->board[SQUARE(pawn_row, target_col + 1)] == pawn) return true;
    }

    // Knights
    char knight = (attacker_color == 0) ? 'N' : 'n';
    int knight_jumps[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
    for (int i = 0; i < 8; i++) {
        int jump_row = target_row + knight_jumps[i][0];
        int jump_col = target_col  + knight_jumps[i][1];
        if (jump_row >= 0 && jump_row < 8 && jump_col >= 0 && jump_col < 8)
            if (state->board[SQUARE(jump_row, jump_col)] == knight) return true;
    }

    // King
    char king = (attacker_color == 0) ? 'K' : 'k';
    for (int drow = -1; drow <= 1; drow++)
        for (int dcol = -1; dcol <= 1; dcol++) {
            if (drow == 0 && dcol == 0) continue;
            int row = target_row + drow, col = target_col + dcol;
            if (row >= 0 && row < 8 && col >= 0 && col < 8)
                if (state->board[SQUARE(row, col)] == king) return true;
        }

    // Rooks / Queens (rows and columns)
    char rook = (attacker_color == 0) ? 'R' : 'r';
    char queen = (attacker_color == 0) ? 'Q' : 'q';
    int orthogonal_directions[4] = {-8, 8, -1, 1};
    for (int d = 0; d < 4; d++) {
        int step = orthogonal_directions[d];
        for (int sq = target_sq + step; sq >= 0 && sq < 64; sq += step) {
            if ((step == -1 || step == 1) && ROW_OF(sq) != ROW_OF(sq - step)) break;
            char found = state->board[sq];
            if (found != EMPTY) {
                if (found == rook || found == queen) return true;
                break;
            }
        }
    }

    // Bishops / Queens (diagonals)
    char bishop = (attacker_color == 0) ? 'B' : 'b';
    int diagonal_directions[4] = {-9, -7, 7, 9};
    for (int d = 0; d < 4; d++) {
        int step = diagonal_directions[d];
        for (int sq = target_sq + step; sq >= 0 && sq < 64; sq += step) {
            if (abs(COL_OF(sq) - COL_OF(sq - step)) != 1) break;
            char found = state->board[sq];
            if (found != EMPTY) {
                if (found == bishop || found == queen) return true;
                break;
            }
        }
    }

    return false;
}


/* -----------------------------------------------------------------------
 * Move generation
 * ----------------------------------------------------------------------- */

void classical_generate_pseudo_legal_moves(GameState* state, MoveList* list) {
    list->count = 0;

    for (int from_sq = 0; from_sq < 64; from_sq++) {
        char moved_piece = state->board[from_sq];
        if (moved_piece == EMPTY || piece_color(moved_piece) != state->side_to_move) continue;

        int from_row = ROW_OF(from_sq);
        int from_col  = COL_OF(from_sq);

        if (moved_piece == 'P' || moved_piece == 'p') {
            int color        = (moved_piece == 'P') ? 0 : 1;
            int direction    = (moved_piece == 'P') ? -1 : 1;
            int start_row = (moved_piece == 'P') ?     6 : 1;
            int to_row       = from_row + direction;

            // Single push (non-promotion)
            int to_sq = from_sq + direction * 8;
            if (to_sq >= 0 && to_sq < 64 &&
                state->board[to_sq] == EMPTY && !(to_row == 0 || to_row == 7))
            {
                list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                // Double push from the starting row
                if (from_row == start_row) {
                    to_sq = from_sq + direction * 16;
                    if (state->board[to_sq] == EMPTY)
                        list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                }
            }

            // Captures (non-promotion)
            for (int col_dir = -1; col_dir <= 1; col_dir += 2) {
                if (from_col + col_dir < 0 || from_col + col_dir > 7) continue;
                int capture_sq = from_sq + direction * 8 + col_dir;
                if (capture_sq >= 0 && capture_sq < 64 &&
                    state->board[capture_sq] != EMPTY &&
                    piece_color(state->board[capture_sq]) != state->side_to_move &&
                    !(to_row == 0 || to_row == 7))
                {
                    list->moves[list->count++] = (Move){from_sq, capture_sq, '\0'};
                }
            }

            // En passant capture
            if (state->en_passant_sq >= 0 && !(to_row == 0 || to_row == 7)) {
                int ep = state->en_passant_sq;
                if (ROW_OF(ep) == to_row && abs(COL_OF(ep) - from_col) == 1)
                    list->moves[list->count++] = (Move){from_sq, ep, '\0'};
            }

            // Promotions (push + capture)
            if (to_row == 0 || to_row == 7) {
                char promotions[4] = {'Q', 'R', 'B', 'N'};
                for (int i = 0; i < 4; i++) {
                    char promo_piece = (color == 0) ? promotions[i] : to_lower(promotions[i]);
                    int push_sq = from_sq + direction * 8;
                    if (push_sq >= 0 && push_sq < 64 && state->board[push_sq] == EMPTY)
                        list->moves[list->count++] = (Move){from_sq, push_sq, promo_piece};
                    for (int col_dir = -1; col_dir <= 1; col_dir += 2) {
                        if (from_col + col_dir < 0 || from_col + col_dir > 7) continue;
                        int capture_sq = from_sq + direction * 8 + col_dir;
                        if (capture_sq >= 0 && capture_sq < 64 && state->board[capture_sq] != EMPTY &&
                            piece_color(state->board[capture_sq]) != state->side_to_move)
                            list->moves[list->count++] = (Move){from_sq, capture_sq, promo_piece};
                    }
                }
            }
        }
        else if (moved_piece == 'R' || moved_piece == 'r') {
            int directions[4][2] = {{0,1},{0,-1},{1,0},{-1,0}};
            for (int d = 0; d < 4; d++) {
                for (int row = from_row + directions[d][0], col = from_col + directions[d][1];
                     row >= 0 && row < 8 && col >= 0 && col < 8;
                     row += directions[d][0], col += directions[d][1])
                {
                    int to_sq = SQUARE(row, col);
                    if (state->board[to_sq] == EMPTY || piece_color(state->board[to_sq]) != state->side_to_move)
                        list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                    if (state->board[to_sq] != EMPTY) break;
                }
            }
        }
        else if (moved_piece == 'N' || moved_piece == 'n') {
            int jumps[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
            for (int i = 0; i < 8; i++) {
                int row = from_row + jumps[i][0], col = from_col + jumps[i][1];
                if (row < 0 || row > 7 || col < 0 || col > 7) continue;
                int to_sq = SQUARE(row, col);
                if (state->board[to_sq] == EMPTY || piece_color(state->board[to_sq]) != state->side_to_move)
                    list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
            }
        }

        else if (moved_piece == 'B' || moved_piece == 'b') {
            int directions[4][2] = {{1,1},{1,-1},{-1,1},{-1,-1}};
            for (int d = 0; d < 4; d++) {
                for (int row = from_row + directions[d][0], col = from_col + directions[d][1];
                     row >= 0 && row < 8 && col >= 0 && col < 8;
                     row += directions[d][0], col += directions[d][1])
                {
                    int to_sq = SQUARE(row, col);
                    if (state->board[to_sq] == EMPTY || piece_color(state->board[to_sq]) != state->side_to_move)
                        list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                    if (state->board[to_sq] != EMPTY) break;
                }
            }
        }
        else if (moved_piece == 'Q' || moved_piece == 'q') {
            int directions[8][2] = {{0,1},{0,-1},{1,0},{-1,0},{1,1},{1,-1},{-1,1},{-1,-1}};
            for (int d = 0; d < 8; d++) {
                for (int row = from_row + directions[d][0], col = from_col + directions[d][1];
                     row >= 0 && row < 8 && col >= 0 && col < 8;
                     row += directions[d][0], col += directions[d][1])
                {
                    int to_sq = SQUARE(row, col);
                    if (state->board[to_sq] == EMPTY || piece_color(state->board[to_sq]) != state->side_to_move)
                        list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                    if (state->board[to_sq] != EMPTY) break;
                }
            }
        }

        else if (moved_piece == 'K' || moved_piece == 'k') {
            for (int drow = -1; drow <= 1; drow++) {
                for (int dcol = -1; dcol <= 1; dcol++) {
                    if (drow == 0 && dcol == 0) continue;
                    int row = from_row + drow, col = from_col + dcol;
                    if (row < 0 || row > 7 || col < 0 || col > 7) continue;
                    int to_sq = SQUARE(row, col);
                    if (state->board[to_sq] == EMPTY || piece_color(state->board[to_sq]) != state->side_to_move)
                        list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                }
            }
            // Castling
            if (moved_piece == 'K' && from_sq == 60) {
                if (state->castle_white_kingside &&
                    state->board[63] == 'R' && state->board[61] == EMPTY && state->board[62] == EMPTY &&
                    !is_square_attacked(state, 60, 1) && !is_square_attacked(state, 61, 1) &&
                    !is_square_attacked(state, 62, 1))
                    list->moves[list->count++] = (Move){60, 62, '\0'};
                if (state->castle_white_queenside &&
                    state->board[56] == 'R' && state->board[59] == EMPTY && state->board[58] == EMPTY && state->board[57] == EMPTY &&
                    !is_square_attacked(state, 60, 1) && !is_square_attacked(state, 59, 1) &&
                    !is_square_attacked(state, 58, 1))
                    list->moves[list->count++] = (Move){60, 58, '\0'};
            }
            if (moved_piece == 'k' && from_sq == 4) {
                if (state->castle_black_kingside &&
                    state->board[7] == 'r' && state->board[5] == EMPTY && state->board[6] == EMPTY &&
                    !is_square_attacked(state, 4, 0) && !is_square_attacked(state, 5, 0) &&
                    !is_square_attacked(state, 6, 0))
                    list->moves[list->count++] = (Move){4, 6, '\0'};
                if (state->castle_black_queenside &&
                    state->board[0] == 'r' && state->board[3] == EMPTY && state->board[2] == EMPTY && state->board[1] == EMPTY &&
                    !is_square_attacked(state, 4, 0) && !is_square_attacked(state, 3, 0) &&
                    !is_square_attacked(state, 2, 0))
                    list->moves[list->count++] = (Move){4, 2, '\0'};
            }
        }
    }
}
