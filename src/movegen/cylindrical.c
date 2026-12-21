/* Move generation for the CYLINDRICAL variant: columns wrap around
 * (the a-file and the h-file are adjacent).
 *
 * How the wrap works: a column is computed without bounds first (it can go
 * below 0 or above 7), then brought back onto the board with ((col % 8) + 8) % 8
 * (the + 8 handles negative columns, since % keeps the sign in C).
 * Rows never wrap: a row outside 0..7 is off the board. */

#include <stdlib.h>              // abs

#include "movegen/movegen.h"
#include "movegen/variants.h"   // own prototypes
#include "core/util.h"

/* -----------------------------------------------------------------------
 * Attack detection
 * ----------------------------------------------------------------------- */

// Returns true if target_sq is attacked by attacker_color
bool cylindrical_is_square_attacked(const GameState* state, int target_sq, int attacker_color) {
    int target_row = ROW_OF(target_sq);
    int target_col  = COL_OF(target_sq);

    // Pawns
    char pawn    = (attacker_color == 0) ? 'P' : 'p';
    int  pawn_dir = (attacker_color == 0) ? 1 : -1; // Direction the pawn attacks from
    // TODO(bug 17): target_row + pawn_dir is not bounds-checked (classical.c checks it). For a square on rank 8
    // attacked by black (e.g. is_king_in_check on a white king on rank 8), SQUARE(-1, col) reads before the
    // GameState (garbage that could equal 'p' and report a false attack); for rank 1 attacked by white it reads
    // board[64..71], i.e. the side_to_move / castling fields. Undefined behavior either way.
    if (state->board[SQUARE(target_row + pawn_dir, (((target_col - 1) % 8) + 8) % 8)] == pawn) return true;
    if (state->board[SQUARE(target_row + pawn_dir, (((target_col + 1) % 8) + 8) % 8)] == pawn) return true;


    // Knights
    char knight = (attacker_color == 0) ? 'N' : 'n';
    int knight_jumps[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
    for (int i = 0; i < 8; i++) {
        int jump_row = target_row + knight_jumps[i][0];
        int jump_col   = target_col  + knight_jumps[i][1];
        if (jump_row >= 0 && jump_row < 8 && jump_col >= -8 && jump_col <16)
            if (state->board[SQUARE(jump_row, ((jump_col % 8) + 8) % 8)] == knight) return true;
    }

    // King
    char king = (attacker_color == 0) ? 'K' : 'k';
    for (int drow = -1; drow <= 1; drow++) {
        for (int dcol = -1; dcol <= 1; dcol++) {
            if (drow == 0 && dcol == 0) continue;
            int row = target_row + drow, col = target_col + dcol;
            if (row >= 0 && row < 8 && col >= -8 && col < 16)
                if (state->board[SQUARE(row, ((col % 8) + 8) % 8)] == king) return true;
        }
    }
    // Rooks / Queens (rows and columns)
    char rook = (attacker_color == 0) ? 'R' : 'r';
    char queen = (attacker_color == 0) ? 'Q' : 'q';
    int directions[4][2] = {{-1,0},{1,0},{0,-1},{0,1}}; // Up, Down, Left, Right
    for (int d = 0; d < 4; d++) {
        int drow = directions[d][0], dcol = directions[d][1];
        for (int step = 1; step < 8; step++) {
            int row = target_row + drow * step;
            int col = target_col + dcol * step;
            if (row < 0 || row >= 8 || col < -8 || col >= 16) break; // Off the board
            char encountered_piece = state->board[SQUARE(row, ((col % 8) + 8) % 8)];
            if (encountered_piece != EMPTY) {
                if (encountered_piece == rook || encountered_piece == queen) return true;
                break; // Blocked by a non-attacking piece
            }
        }
    }

    // Bishops / Queens (diagonals)
    char bishop = (attacker_color == 0) ? 'B' : 'b';
    int diagonal_directions[4][2] = {{-1,-1},{-1,1},{1,-1},{1,1}}; // Up-Left, Up-Right, Down-Left, Down-Right
    for (int d = 0; d < 4; d++) {
        int drow = diagonal_directions[d][0], dcol = diagonal_directions[d][1];
        for (int step = 1; step < 8; step++) {
            int row = target_row + drow * step;
            int col = target_col + dcol * step;
            if (row < 0 || row >= 8 || col < -8 || col >= 16) break; // Off the board
            char encountered_piece = state->board[SQUARE(row, ((col % 8) + 8) % 8)];
            if (encountered_piece != EMPTY) {
                if (encountered_piece == bishop || encountered_piece == queen) return true;
                break; // Blocked by a non-attacking piece
            }
        }
    }
    return false;
}

/* -----------------------------------------------------------------------
 * Move generation
 * ----------------------------------------------------------------------- */

void cylindrical_generate_pseudo_legal_moves(GameState* state, MoveList* list) {
    list->count = 0;

    for (int from_sq = 0; from_sq < 64; from_sq++) {
        char moved_piece = state->board[from_sq];
        if (moved_piece == EMPTY || piece_color(moved_piece) != state->side_to_move) continue;

        int from_row   = ROW_OF(from_sq);
        int from_col  = COL_OF(from_sq);

        if (moved_piece == 'P' || moved_piece == 'p') {
            int color        = (moved_piece == 'P') ? 0 : 1;
            int direction    = (moved_piece == 'P') ? -1 : 1;
            int start_row = (moved_piece == 'P') ?     6 : 1;
            int to_row       = from_row + direction;

            // Single push (non-promotion)
            int to_col = from_col;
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
                to_col = from_col + col_dir;
                to_sq = SQUARE(to_row, ((to_col % 8) + 8) % 8);
                if (to_sq >= 0 && to_sq < 64 &&
                    state->board[to_sq] != EMPTY && piece_color(state->board[to_sq]) != state->side_to_move && !(to_row == 0 || to_row == 7))
                {
                    list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                }
            }

            // En passant capture
            if (state->en_passant_sq >= 0 && !(to_row == 0 || to_row == 7)) {
                for (int col_dir = -1; col_dir <= 1; col_dir += 2) {
                    to_col = from_col + col_dir;
                    to_sq = SQUARE(to_row, ((to_col % 8) + 8) % 8);
                    if (to_sq == state->en_passant_sq) {
                        list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                    }
                }
            }

            // Promotions (push + capture)
            if (to_row == 0 || to_row == 7) {
                char promotions[4] = {'Q', 'R', 'B', 'N'};
                for (int i = 0; i < 4; i++) {
                    char promo_piece = (color == 0) ? promotions[i] : to_lower(promotions[i]);
                    to_sq = from_sq + direction * 8;
                    if (state->board[to_sq] == EMPTY) {
                        list->moves[list->count++] = (Move){from_sq, to_sq, promo_piece};
                    }
                    for (int col_dir = -1; col_dir <= 1; col_dir += 2) {
                        int to_col = from_col + col_dir;
                        to_sq = SQUARE(to_row, ((to_col % 8) + 8) % 8);
                        if (to_sq >= 0 && to_sq < 64 &&
                            state->board[to_sq] != EMPTY && piece_color(state->board[to_sq]) != state->side_to_move)
                        {
                            list->moves[list->count++] = (Move){from_sq, to_sq, promo_piece};
                        }
                    }
                }
             }
        }
        if (moved_piece == 'R' || moved_piece == 'r'|| moved_piece == 'Q' || moved_piece == 'q') {
            // Each entry is a step sign used twice: [0] for the vertical loop, [1] for the horizontal one
            // (d = 0: down and right, d = 1: up and left)
            int directions[2][2] = {{1,1},{-1,-1}};
            // Left and right along a rank reach the same squares from opposite sides: add each once
            bool visited_squares[64] = {0};
            for (int d = 0; d < 2; d++){
                for (int row = from_row + directions[d][0]; row >= 0 && row < 8; row += directions[d][0]){
                    int to_sq = SQUARE(row , from_col);
                    if (state->board[to_sq] == EMPTY || piece_color(state->board[to_sq]) != state->side_to_move)
                        if (!visited_squares[to_sq]) {
                            list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                            visited_squares[to_sq] = true;
                        }
                    if (state->board[to_sq] != EMPTY) break; // Blocked
                }
                for (int col = from_col + directions[d][1]; col >= -7 && col < 16; col += directions[d][1]){
                    int to_sq = SQUARE(from_row , ((col % 8) + 8) % 8);
                    if (state->board[to_sq] == EMPTY || piece_color(state->board[to_sq]) != state->side_to_move)
                        if (!visited_squares[to_sq]) {
                            list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                            visited_squares[to_sq] = true;
                        }
                    if (state->board[to_sq] != EMPTY) break; // Blocked
                }
            }
        }
        if (moved_piece == 'N' || moved_piece == 'n') {
            int jumps[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
            for (int i = 0; i < 8; i++) {
                int row = from_row + jumps[i][0], col = from_col + jumps[i][1];
                if (row < 0 || row > 7 ) continue;
                int to_sq = SQUARE(row, ((col % 8) + 8) % 8); // Horizontal wrap-around handling
                if (state->board[to_sq] == EMPTY || piece_color(state->board[to_sq]) != state->side_to_move)
                    list->moves[list->count++] = (Move){from_sq, to_sq};
            }
        }

        if (moved_piece == 'B' || moved_piece == 'b'|| moved_piece == 'Q' || moved_piece == 'q') {
            bool visited_squares[64] = {0}; // Two diagonals can meet 4 ranks away: add each square once
            int directions[4][2] = {{1,1},{1,-1},{-1,1},{-1,-1}};
            for (int d = 0; d < 4; d++) {
                for (int row = from_row + directions[d][0], col = from_col + directions[d][1]; row >= 0 && row < 8 && col >= -7 && col < 16; row += directions[d][0], col += directions[d][1]) {
                    int to_sq = SQUARE(row, ((col % 8) + 8) % 8); // horizontal wrap across the edges
                    if (state->board[to_sq] == EMPTY || piece_color(state->board[to_sq]) != state->side_to_move)
                        if (!visited_squares[to_sq]) {
                            list->moves[list->count++] = (Move){from_sq, to_sq,'\0'};
                            visited_squares[to_sq] = true;
                        }
                    if (state->board[to_sq] != EMPTY) break;
                }
            }
        }
        else if (moved_piece == 'K' || moved_piece == 'k') {
            for (int drow = -1; drow <= 1; drow++) {
                for (int dcol = -1; dcol <= 1; dcol++) {
                    if (drow == 0 && dcol == 0) continue;
                    int row = from_row + drow, col = from_col + dcol;
                    if (row < 0 || row > 7 ) continue;
                    int to_sq = SQUARE(row, ((col % 8) + 8) % 8);// Horizontal wrap across the edges
                    if (state->board[to_sq] == EMPTY || piece_color(state->board[to_sq]) != state->side_to_move)
                        list->moves[list->count++] = (Move){from_sq, to_sq,'\0'};
                }
            }
            // Castling
            // TODO(bug 18): unlike classical.c, does not check that the rook is on its corner. A FEN with a
            // castling right but no rook there (e.g. "K" without a rook on h1) makes this generate castling,
            // and make_move then "moves" the empty corner square onto f1/d1.
            if (moved_piece == 'K' && from_sq == 60) {
                if (state->castle_white_kingside &&
                    state->board[61] == EMPTY && state->board[62] == EMPTY &&
                    !is_square_attacked(state, 60, 1) && !is_square_attacked(state, 61, 1) &&
                    !is_square_attacked(state, 62, 1) && !is_square_attacked(state, 63, 1))
                    list->moves[list->count++] = (Move){60, 62, '\0'};
                if (state->castle_white_queenside &&
                    state->board[59] == EMPTY && state->board[58] == EMPTY && state->board[57] == EMPTY &&
                    !is_square_attacked(state, 60, 1) && !is_square_attacked(state, 59, 1) &&
                    !is_square_attacked(state, 58, 1)&& !is_square_attacked(state, 57, 1) && !is_square_attacked(state, 56, 1))
                    list->moves[list->count++] = (Move){60, 58, '\0'};
            }
            if (moved_piece == 'k' && from_sq == 4) {
                if (state->castle_black_kingside &&
                    state->board[5] == EMPTY && state->board[6] == EMPTY &&
                    !is_square_attacked(state, 4, 0) && !is_square_attacked(state, 5, 0) &&
                    !is_square_attacked(state, 6, 0)&& !is_square_attacked(state, 7, 0))
                    list->moves[list->count++] = (Move){4, 6, '\0'};
                if (state->castle_black_queenside &&
                    state->board[3] == EMPTY && state->board[2] == EMPTY && state->board[1] == EMPTY &&
                    !is_square_attacked(state, 4, 0) && !is_square_attacked(state, 3, 0) &&
                    !is_square_attacked(state, 2, 0)&& !is_square_attacked(state, 1, 0) && !is_square_attacked(state, 0, 0))
                    list->moves[list->count++] = (Move){4, 2, '\0'};
            }
        }
    }
}
