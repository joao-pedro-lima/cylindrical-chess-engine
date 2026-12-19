#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L   // clock_gettime (POSIX wall clock)
#endif

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>   // QueryPerformanceCounter (wall clock)
#endif


/* -----------------------------------------------------------------------
 * Constants
 * ----------------------------------------------------------------------- */

#define EMPTY          '.'
#define INF_SCORE      1000000
#define MAX_DEPTH 100
#define MAX_MOVES      256

#define SQUARE(row, col)  ((row) * 8 + (col))
#define ROW_OF(index)     ((index) / 8)
#define COL_OF(index)     ((index) % 8)

int PST_PAWN[64] = {
    0, 0, 0, 0, 0, 0, 0, 0,
    50, 50, 50, 50, 50, 50, 50, 50,
    10, 10, 20, 30, 30, 20, 10, 10,
    5, 5, 10, 25, 25, 10, 5, 5,
    0, 0, 0, 20, 20, 0, 0, 0,
    5, -5, -10, 0, 0, -10, -5, 5,
    5, 10, 10, -20, -20, 10, 10, 5,
    0, 0, 0, 0, 0, 0, 0, 0
};

int PST_KNIGHT[64] = {
    -50, -40, -30, -30, -30, -30, -40, -50,
    -40, -20, 0, 0, 0, 0, -20, -40,
    -30, 0, 10, 15, 15, 10, 0, -30,
    -30, 5, 15, 20, 20, 15, 5, -30,
    -30, 0, 15, 20, 20, 15, 0, -30,
    -30, 5, 10, 15, 15, 10, 5, -30,
    -40, -20, 0, 5, 5, 0, -20, -40,
    -50,-40,-30,-30,-30,-30,-40,-50
};

int PST_BISHOP[64] = {
    -20, -10, -10, -10, -10, -10, -10, -20,
    -10, 0, 0, 0, 0, 0, 0, -10,
    -10, 0, 5, 10, 10, 5, 0, -10,
    -10, 5, 5, 10, 10, 5, 5, -10,
    -10, 0, 10, 10, 10, 10, 0, -10,
    -10, 5, 5, 5, 5, 5, 5, -10,
    -10, 5, 0, 0, 0, 0, 5,-10,
    -20,-10,-10,-10,-10,-10,-10,-20
};

int PST_ROOK[64] = {
    0, 0, 0, 0, 0, 0, 0, 0,
    5, 10, 10, 10, 10, 10, 10, 5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    0, 0, 0, 5, 5, 0, 0, 0
};

int PST_QUEEN[64] = {
    -20, -10, -10, -5, -5, -10, -10, -20,
    -10, 0, 0, 0, 0, 0, 0, -10,
    -10, 0, 5, 5, 5, 5, 0, -10,
    -5, 0, 5, 5, 5, 5, 0, -5,
    0, 0, 5, 5, 5, 5, 0,-10,
    -10, 5, 5, 5, 5, 5, 0,-10,
    -10, 0, 5, 0, 0, 0, 0,-10,
    -20,-10,-10,-5,-5,-10,-10,-20
};

int PST_KING_MIDGAME[64] = {
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -20, -30, -30, -40, -40, -30, -30, -20,
    -10, -20, -20, -20, -20, -20, -20, -10,
    20, 20, 0, 0, 0, 0, 20, 20,
    20, 30, 10, 0, 0, 10, 30, 20
};

int PST_KING_ENDGAME[64] = {
    -50, -40, -30, -20, -20, -30, -40, -50,
    -30, -20, -10, 0, 0, -10, -20, -30,
    -30, -10, 20, 30, 30, 20, -10, -30,
    -30, -10, 30, 40, 40, 30, -10, -30,
    -30, -10, 30, 40, 40, 30, -10, -30,
    -30, -10, 20, 30, 30, 20, -10, -30,
    -30, -30, 0, 0, 0, 0, -30, -30,
    -50, -30, -30, -30, -30, -30, -30, -50
};

/* -----------------------------------------------------------------------
 * Structures
 * ----------------------------------------------------------------------- */

// Everything needed to undo a move (make/unmake)
typedef struct {
    char captured_piece;
    int  castle_white_kingside;
    int  castle_white_queenside;
    int  castle_black_kingside;
    int  castle_black_queenside;
    int  white_king_sq;
    int  black_king_sq;
    int  material_score;
    int  castle_rook_from;
    int  castle_rook_to;
    char castle_rook_piece;
    int  prev_en_passant_sq;
    int  ep_captured_pawn_sq;
} Undo;

typedef struct {
    char board[64];
    int  side_to_move;
    int  castle_white_kingside;
    int  castle_white_queenside;
    int  castle_black_kingside;
    int  castle_black_queenside;
    int  white_king_sq;
    int  black_king_sq;
    int  material_score;
    int  en_passant_sq;
} GameState;

typedef struct {
    int  from;
    int  to;
    char promotion;  // 'Q', 'R', 'B', 'N' or '\0'
} Move;

typedef struct {
    Move moves[MAX_MOVES];
    int  count;
} MoveList;

typedef struct {
    Move killer_moves[MAX_DEPTH][2];
    int  history[64][64];
} SearchInfo;


/* -----------------------------------------------------------------------
 * Global variables
 * ----------------------------------------------------------------------- */

// (no transposition table)


/* -----------------------------------------------------------------------
 * Basic utilities
 * ----------------------------------------------------------------------- */

char to_lower(char c) {
    if (c >= 'A' && c <= 'Z') return c + ('a' - 'A');
    return c;
}

char to_upper(char c) {
    if (c >= 'a' && c <= 'z') return c - ('a' - 'A');
    return c;
}

bool is_upper(char c) {
    return (c >= 'A' && c <= 'Z');
}

int piece_color(char piece) {
    if (piece >= 'A' && piece <= 'Z') return 0;
    if (piece >= 'a' && piece <= 'z') return 1;
    return -1;
}

int piece_value(char piece) {
    switch(piece) {
        case 'P': return  100;  case 'N': return  320;  case 'B': return  330;
        case 'R': return  500;  case 'Q': return  900;  case 'K': return  20000;
        case 'p': return -100;  case 'n': return -320;  case 'b': return -330;
        case 'r': return -500;  case 'q': return -900;  case 'k': return -20000;
        default:  return 0;
    }
}

char* move_to_string(Move move, char* buffer) {
    buffer[0] = 'a' + COL_OF(move.from);
    buffer[1] = '8' - ROW_OF(move.from);
    buffer[2] = 'a' + COL_OF(move.to);
    buffer[3] = '8' - ROW_OF(move.to);
    if (move.promotion) {
        buffer[4] = move.promotion;
        buffer[5] = '\0';
    } else {
        buffer[4] = '\0';
    }
    return buffer;
}

Move string_to_move(char notation[5]) {
    Move move;
    move.from = SQUARE('8' - notation[1], notation[0] - 'a');
    move.to     = SQUARE('8' - notation[3], notation[2] - 'a');
    move.promotion = (notation[4] != '\0') ? notation[4] : '\0';
    return move;
}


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
    state->white_king_sq    = 60;
    state->black_king_sq    = 4;
    state->en_passant_sq    = -1;

    state->material_score = 0;
    for (int i = 0; i < 64; i++)
        state->material_score += piece_value(state->board[i]);
}

void load_fen(GameState* state, char* fen) {
    for (int i = 0; i < 64; i++) state->board[i] = '.';
    state->castle_white_kingside = state->castle_white_queenside = 0;
    state->castle_black_kingside = state->castle_black_queenside = 0;

    int sq_index = 0, pos = 0;
    while (fen[pos] && fen[pos] != ' ' && sq_index < 64) {
        if (fen[pos] >= '1' && fen[pos] <= '8')
            sq_index += fen[pos] - '0';
        else if (fen[pos] != '/')
            state->board[sq_index++] = fen[pos];
        pos++;
    }

    while (fen[pos] == ' ') pos++;
    state->side_to_move = (fen[pos] == 'w') ? 0 : 1;

    while (fen[pos] && fen[pos] != ' ') pos++;
    while (fen[pos] == ' ') pos++;
    while (fen[pos] && fen[pos] != ' ') {
        if (fen[pos] == 'K') state->castle_white_kingside = 1;
        if (fen[pos] == 'Q') state->castle_white_queenside = 1;
        if (fen[pos] == 'k') state->castle_black_kingside = 1;
        if (fen[pos] == 'q') state->castle_black_queenside = 1;
        pos++;
    }

    while (fen[pos] == ' ') pos++;
    state->en_passant_sq = -1;
    if (fen[pos] && fen[pos] != '-' && fen[pos] >= 'a' && fen[pos] <= 'h') {
        int ep_col   = fen[pos]     - 'a';
        int ep_row = '8' - fen[pos + 1];
        state->en_passant_sq = SQUARE(ep_row, ep_col);
    }

    state->white_king_sq = state->black_king_sq = -1;
    state->material_score = 0;
    for (int sq_i = 0; sq_i < 64; sq_i++) {
        if (state->board[sq_i] == 'K') state->white_king_sq = sq_i;
        if (state->board[sq_i] == 'k') state->black_king_sq   = sq_i;
        state->material_score += piece_value(state->board[sq_i]);
    }
}

void print_board(GameState* state) {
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
 * ----------------------------------------------------------------------- */

Undo make_move(GameState* state, Move move) {
    Undo undo;
    char moved_piece = state->board[move.from];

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
    undo.prev_en_passant_sq      = state->en_passant_sq;
    undo.ep_captured_pawn_sq     = -1;

    // Capture
    if (undo.captured_piece != EMPTY)
        state->material_score -= piece_value(undo.captured_piece);

    // En passant capture
    if ((moved_piece == 'P' || moved_piece == 'p')
        && undo.captured_piece == EMPTY
        && move.to == state->en_passant_sq
        && COL_OF(move.to) != COL_OF(move.from))
    {
        int pawn_sq  = move.to + ((moved_piece == 'P') ? 8 : -8);
        char captured_pawn = state->board[pawn_sq];
        undo.ep_captured_pawn_sq = pawn_sq;
        state->material_score -= piece_value(captured_pawn);
        state->board[pawn_sq] = EMPTY;
    }

    // Promotion
    char final_piece = moved_piece;
    if (move.promotion) {
        final_piece = (piece_color(moved_piece) == 0)
                       ? to_upper(move.promotion)
                       : to_lower(move.promotion);
        state->material_score += piece_value(final_piece) - piece_value(moved_piece);
    }

    // Castling rights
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

    // Castling: move the rook
    if (moved_piece == 'K' && move.from == 60 && abs(move.to - move.from) == 2) {
        if (move.to == 62) { undo.castle_rook_from = 63; undo.castle_rook_to = 61; }
        else                 { undo.castle_rook_from = 56; undo.castle_rook_to = 59; }
    }
    if (moved_piece == 'k' && move.from == 4 && abs(move.to - move.from) == 2) {
        if (move.to == 6)    { undo.castle_rook_from = 7;        undo.castle_rook_to = 5;           }
        else                 { undo.castle_rook_from = 0;        undo.castle_rook_to = 3;           }
    }
    if (undo.castle_rook_from != -1) {
        undo.castle_rook_piece = state->board[undo.castle_rook_from];
        state->board[undo.castle_rook_to] = undo.castle_rook_piece;
        state->board[undo.castle_rook_from]         = EMPTY;
    }

    if (moved_piece == 'K') state->white_king_sq = move.to;
    if (moved_piece == 'k') state->black_king_sq = move.to;

    state->board[move.to]      = final_piece;
    state->board[move.from] = EMPTY;

    state->en_passant_sq = -1;
    if ((moved_piece == 'P' || moved_piece == 'p') && abs(move.to - move.from) == 16)
        state->en_passant_sq = (move.from + move.to) / 2;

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
    state->side_to_move    ^= 1;
    state->en_passant_sq    = undo.prev_en_passant_sq;
}


/* -----------------------------------------------------------------------
 * Attack detection
 * ----------------------------------------------------------------------- */

bool is_square_attacked(const GameState* state, int target_sq, int attacker_color) {
    int target_row = ROW_OF(target_sq);
    int target_col  = COL_OF(target_sq);

    char pawn = (attacker_color == 0) ? 'P' : 'p';
    int  dir  = (attacker_color == 0) ? -1     :  1;
    int  l    = target_row - dir;
    if (l >= 0 && l < 8) {
        if (target_col > 0 && state->board[SQUARE(l, target_col - 1)] == pawn) return true;
        if (target_col < 7 && state->board[SQUARE(l, target_col + 1)] == pawn) return true;
    }

    char knight = (attacker_color == 0) ? 'N' : 'n';
    int knight_jumps[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
    for (int i = 0; i < 8; i++) {
        int ls = target_row + knight_jumps[i][0];
        int cs = target_col  + knight_jumps[i][1];
        if (ls >= 0 && ls < 8 && cs >= 0 && cs < 8)
            if (state->board[SQUARE(ls, cs)] == knight) return true;
    }

    char king = (attacker_color == 0) ? 'K' : 'k';
    for (int dl = -1; dl <= 1; dl++)
        for (int dc = -1; dc <= 1; dc++) {
            if (dl == 0 && dc == 0) continue;
            int lk = target_row + dl, ck = target_col + dc;
            if (lk >= 0 && lk < 8 && ck >= 0 && ck < 8)
                if (state->board[SQUARE(lk, ck)] == king) return true;
        }

    char rook = (attacker_color == 0) ? 'R' : 'r';
    char queen = (attacker_color == 0) ? 'Q' : 'q';
    int orthogonal_directions[4] = {-8, 8, -1, 1};
    for (int d = 0; d < 4; d++) {
        int step = orthogonal_directions[d];
        for (int cs = target_sq + step; cs >= 0 && cs < 64; cs += step) {
            if ((step == -1 || step == 1) && ROW_OF(cs) != ROW_OF(cs - step)) break;
            char found = state->board[cs];
            if (found != EMPTY) {
                if (found == rook || found == queen) return true;
                break;
            }
        }
    }

    char bishop = (attacker_color == 0) ? 'B' : 'b';
    int diagonal_directions[4] = {-9, -7, 7, 9};
    for (int d = 0; d < 4; d++) {
        int step = diagonal_directions[d];
        for (int cs = target_sq + step; cs >= 0 && cs < 64; cs += step) {
            if (abs(COL_OF(cs) - COL_OF(cs - step)) != 1) break;
            char found = state->board[cs];
            if (found != EMPTY) {
                if (found == bishop || found == queen) return true;
                break;
            }
        }
    }

    return false;
}

bool is_king_in_check(GameState* state, int color) {
    int king_sq = (color == 0) ? state->white_king_sq : state->black_king_sq;
    return king_sq >= 0 && is_square_attacked(state, king_sq, 1 - color);
}


/* -----------------------------------------------------------------------
 * Move validation
 * ----------------------------------------------------------------------- */

bool is_legal(GameState* state, Move move) {
    if (move.from < 0 || move.from >= 64 ||
        move.to < 0     || move.to >= 64) return false;
    if (move.from == move.to) return false;
    char piece = state->board[move.from];
    if (piece == EMPTY || piece_color(piece) != state->side_to_move) return false;
    if (piece_color(state->board[move.to]) == state->side_to_move) return false;

    int color = piece_color(piece);
    Undo undo = make_move(state, move);
    bool ok = !is_king_in_check(state, color);
    unmake_move(state, move, undo);
    return ok;
}


/* -----------------------------------------------------------------------
 * Move generation
 * ----------------------------------------------------------------------- */

void generate_pseudo_legal_moves(GameState* state, MoveList* list) {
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

            int to_sq = from_sq + direction * 8;
            if (to_sq >= 0 && to_sq < 64 &&
                state->board[to_sq] == EMPTY && !(to_row == 0 || to_row == 7))
            {
                list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                if (from_row == start_row) {
                    to_sq = from_sq + direction * 16;
                    if (state->board[to_sq] == EMPTY)
                        list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                }
            }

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

            if (state->en_passant_sq >= 0 && !(to_row == 0 || to_row == 7)) {
                int ep = state->en_passant_sq;
                if (ROW_OF(ep) == to_row && abs(COL_OF(ep) - from_col) == 1)
                    list->moves[list->count++] = (Move){from_sq, ep, '\0'};
            }

            if (to_row == 0 || to_row == 7) {
                char promotions[4] = {'Q', 'R', 'B', 'N'};
                for (int i = 0; i < 4; i++) {
                    char pp = (color == 0) ? promotions[i] : to_lower(promotions[i]);
                    int ca = from_sq + direction * 8;
                    if (ca >= 0 && ca < 64 && state->board[ca] == EMPTY)
                        list->moves[list->count++] = (Move){from_sq, ca, pp};
                    for (int col_dir = -1; col_dir <= 1; col_dir += 2) {
                        if (from_col + col_dir < 0 || from_col + col_dir > 7) continue;
                        int cc = from_sq + direction * 8 + col_dir;
                        if (cc >= 0 && cc < 64 && state->board[cc] != EMPTY &&
                            piece_color(state->board[cc]) != state->side_to_move)
                            list->moves[list->count++] = (Move){from_sq, cc, pp};
                    }
                }
            }
        }
        else if (moved_piece == 'R' || moved_piece == 'r') {
            int directions[4][2] = {{0,1},{0,-1},{1,0},{-1,0}};
            for (int d = 0; d < 4; d++) {
                for (int l = from_row + directions[d][0], c = from_col + directions[d][1];
                     l >= 0 && l < 8 && c >= 0 && c < 8;
                     l += directions[d][0], c += directions[d][1])
                {
                    int ca = SQUARE(l, c);
                    if (state->board[ca] == EMPTY || piece_color(state->board[ca]) != state->side_to_move)
                        list->moves[list->count++] = (Move){from_sq, ca, '\0'};
                    if (state->board[ca] != EMPTY) break;
                }
            }
        }
        else if (moved_piece == 'N' || moved_piece == 'n') {
            int jumps[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
            for (int i = 0; i < 8; i++) {
                int l = from_row + jumps[i][0], c = from_col + jumps[i][1];
                if (l < 0 || l > 7 || c < 0 || c > 7) continue;
                int ca = SQUARE(l, c);
                if (state->board[ca] == EMPTY || piece_color(state->board[ca]) != state->side_to_move)
                    list->moves[list->count++] = (Move){from_sq, ca, '\0'};
            }
        }
        else if (moved_piece == 'B' || moved_piece == 'b') {
            int directions[4][2] = {{1,1},{1,-1},{-1,1},{-1,-1}};
            for (int d = 0; d < 4; d++) {
                for (int l = from_row + directions[d][0], c = from_col + directions[d][1];
                     l >= 0 && l < 8 && c >= 0 && c < 8;
                     l += directions[d][0], c += directions[d][1])
                {
                    int ca = SQUARE(l, c);
                    if (state->board[ca] == EMPTY || piece_color(state->board[ca]) != state->side_to_move)
                        list->moves[list->count++] = (Move){from_sq, ca, '\0'};
                    if (state->board[ca] != EMPTY) break;
                }
            }
        }
        else if (moved_piece == 'Q' || moved_piece == 'q') {
            int directions[8][2] = {{0,1},{0,-1},{1,0},{-1,0},{1,1},{1,-1},{-1,1},{-1,-1}};
            for (int d = 0; d < 8; d++) {
                for (int l = from_row + directions[d][0], c = from_col + directions[d][1];
                     l >= 0 && l < 8 && c >= 0 && c < 8;
                     l += directions[d][0], c += directions[d][1])
                {
                    int ca = SQUARE(l, c);
                    if (state->board[ca] == EMPTY || piece_color(state->board[ca]) != state->side_to_move)
                        list->moves[list->count++] = (Move){from_sq, ca, '\0'};
                    if (state->board[ca] != EMPTY) break;
                }
            }
        }
        else if (moved_piece == 'K' || moved_piece == 'k') {
            for (int dl = -1; dl <= 1; dl++) {
                for (int dc = -1; dc <= 1; dc++) {
                    if (dl == 0 && dc == 0) continue;
                    int l = from_row + dl, c = from_col + dc;
                    if (l < 0 || l > 7 || c < 0 || c > 7) continue;
                    int ca = SQUARE(l, c);
                    if (state->board[ca] == EMPTY || piece_color(state->board[ca]) != state->side_to_move)
                        list->moves[list->count++] = (Move){from_sq, ca, '\0'};
                }
            }
            if (moved_piece == 'K' && from_sq == 60) {
                if (state->castle_white_kingside &&
                    state->board[61] == EMPTY && state->board[62] == EMPTY &&
                    !is_square_attacked(state, 60, 1) && !is_square_attacked(state, 61, 1) &&
                    !is_square_attacked(state, 62, 1))
                    list->moves[list->count++] = (Move){60, 62, '\0'};
                if (state->castle_white_queenside &&
                    state->board[59] == EMPTY && state->board[58] == EMPTY && state->board[57] == EMPTY &&
                    !is_square_attacked(state, 60, 1) && !is_square_attacked(state, 59, 1) &&
                    !is_square_attacked(state, 58, 1))
                    list->moves[list->count++] = (Move){60, 58, '\0'};
            }
            if (moved_piece == 'k' && from_sq == 4) {
                if (state->castle_black_kingside &&
                    state->board[5] == EMPTY && state->board[6] == EMPTY &&
                    !is_square_attacked(state, 4, 0) && !is_square_attacked(state, 5, 0) &&
                    !is_square_attacked(state, 6, 0))
                    list->moves[list->count++] = (Move){4, 6, '\0'};
                if (state->castle_black_queenside &&
                    state->board[3] == EMPTY && state->board[2] == EMPTY && state->board[1] == EMPTY &&
                    !is_square_attacked(state, 4, 0) && !is_square_attacked(state, 3, 0) &&
                    !is_square_attacked(state, 2, 0))
                    list->moves[list->count++] = (Move){4, 2, '\0'};
            }
        }
    }
}

void filter_legal_moves(GameState* state, MoveList* list) {
    int nb = 0;
    for (int i = 0; i < list->count; i++)
        if (is_legal(state, list->moves[i]))
            list->moves[nb++] = list->moves[i];
    list->count = nb;
}


/* -----------------------------------------------------------------------
 * Move ordering (no TT move — MVV-LVA + killers + history)
 * ----------------------------------------------------------------------- */

int move_order_score(GameState* state, Move move, int depth, SearchInfo* info) {
    char captured_piece = state->board[move.to];
    char moved_piece    = state->board[move.from];

    if (captured_piece != EMPTY) {
        int victim_val    = abs(piece_value(captured_piece));
        int attacker_val = abs(piece_value(moved_piece));
        return 10000 + victim_val * 10 - attacker_val / 10;
    }

    if (depth < MAX_DEPTH) {
        if (info->killer_moves[depth][0].from == move.from &&
            info->killer_moves[depth][0].to          == move.to) return 9000;
        if (info->killer_moves[depth][1].from == move.from &&
            info->killer_moves[depth][1].to          == move.to) return 8000;
    }

    return info->history[move.from][move.to];
}

void sort_moves(GameState* state, MoveList* list, int depth, SearchInfo* info) {
    for (int i = 0; i < list->count - 1; i++) {
        int best_idx   = i;
        int best_score = move_order_score(state, list->moves[i], depth, info);
        for (int j = i + 1; j < list->count; j++) {
            int s = move_order_score(state, list->moves[j], depth, info);
            if (s > best_score) { best_score = s; best_idx = j; }
        }
        if (best_idx != i) {
            Move tmp               = list->moves[i];
            list->moves[i]         = list->moves[best_idx];
            list->moves[best_idx] = tmp;
        }
    }
}


/* -----------------------------------------------------------------------
 * Static evaluation
 * ----------------------------------------------------------------------- */

bool is_checkmate(GameState* state) {
    if (!is_king_in_check(state, state->side_to_move)) return false;
    MoveList list;
    generate_pseudo_legal_moves(state, &list);
    filter_legal_moves(state, &list);
    return list.count == 0;
}

int phase_value(char piece) {
    if (piece == 'P' || piece == 'p') return 0;
    if (piece == 'N' || piece == 'n') return 1;
    if (piece == 'B' || piece == 'b') return 1;
    if (piece == 'R' || piece == 'r') return 2;
    if (piece == 'Q' || piece == 'q') return 4;
    return 0;
}

int game_phase(GameState* state) {
    int material = 0;
    for (int i = 0; i < 64; i++) {
        char p = state->board[i];
        if (p != EMPTY) material += phase_value(p);
    }
    return (256 * (16 - material)) / 16;
}

int pst_score(char piece, int sq_index, int phase) {
    int sq    = (piece_color(piece) == 1) ? (sq_index ^ 56) : sq_index;
    int sign = (piece_color(piece) == 0) ? 1 : -1;
    if (piece == 'P' || piece == 'p') return sign * PST_PAWN[sq];
    if (piece == 'N' || piece == 'n') return sign * PST_KNIGHT[sq];
    if (piece == 'B' || piece == 'b') return sign * PST_BISHOP[sq];
    if (piece == 'R' || piece == 'r') return sign * PST_ROOK[sq];
    if (piece == 'Q' || piece == 'q') return sign * PST_QUEEN[sq];
    if (piece == 'K' || piece == 'k')
        return sign * ((PST_KING_MIDGAME[sq] * (256 - phase) + PST_KING_ENDGAME[sq] * phase) / 256);
    return 0;
}

static const int MOBILITY_WEIGHT[] = { 0, 4, 3, 2, 1, 0 };

int piece_mobility(const GameState* state, int sq_index) {
    char piece = state->board[sq_index];
    if (piece == EMPTY) return 0;

    char type   = to_lower(piece);
    int color = piece_color(piece);
    int mobility = 0;
    int row = ROW_OF(sq_index), col = COL_OF(sq_index);

    if (type == 'n') {
        int jumps[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
        for (int i = 0; i < 8; i++) {
            int l = row + jumps[i][0], c = col + jumps[i][1];
            if (l < 0 || l > 7 || c < 0 || c > 7) continue;
            if (piece_color(state->board[SQUARE(l,c)]) != color) mobility++;
        }
        return mobility * MOBILITY_WEIGHT[1];
    }
    if (type == 'b') {
        int dirs[4][2] = {{1,1},{1,-1},{-1,1},{-1,-1}};
        for (int d = 0; d < 4; d++) {
            for (int l = row+dirs[d][0], c = col+dirs[d][1];
                 l >= 0 && l < 8 && c >= 0 && c < 8;
                 l += dirs[d][0], c += dirs[d][1]) {
                int ca = SQUARE(l, c);
                if (piece_color(state->board[ca]) != color) mobility++;
                if (state->board[ca] != EMPTY) break;
            }
        }
        return mobility * MOBILITY_WEIGHT[2];
    }
    if (type == 'r') {
        int dirs[4][2] = {{0,1},{0,-1},{1,0},{-1,0}};
        for (int d = 0; d < 4; d++) {
            for (int l = row+dirs[d][0], c = col+dirs[d][1];
                 l >= 0 && l < 8 && c >= 0 && c < 8;
                 l += dirs[d][0], c += dirs[d][1]) {
                int ca = SQUARE(l, c);
                if (piece_color(state->board[ca]) != color) mobility++;
                if (state->board[ca] != EMPTY) break;
            }
        }
        return mobility * MOBILITY_WEIGHT[3];
    }
    if (type == 'q') {
        int dirs[8][2] = {{0,1},{0,-1},{1,0},{-1,0},{1,1},{1,-1},{-1,1},{-1,-1}};
        for (int d = 0; d < 8; d++) {
            for (int l = row+dirs[d][0], c = col+dirs[d][1];
                 l >= 0 && l < 8 && c >= 0 && c < 8;
                 l += dirs[d][0], c += dirs[d][1]) {
                int ca = SQUARE(l, c);
                if (piece_color(state->board[ca]) != color) mobility++;
                if (state->board[ca] != EMPTY) break;
            }
        }
        return mobility * MOBILITY_WEIGHT[4];
    }
    return 0;
}

int evaluate_mobility(const GameState* state) {
    int score = 0;
    for (int i = 0; i < 64; i++) {
        char piece = state->board[i];
        if (piece == EMPTY) continue;
        int m = piece_mobility(state, i);
        score += (piece_color(piece) == 0) ? m : -m;
    }
    return score;
}

int evaluate_position(GameState* state) {
    int score = state->material_score;
    int phase = game_phase(state);
    for (int i = 0; i < 64; i++) {
        char piece = state->board[i];
        if (piece != EMPTY) score += pst_score(piece, i, phase);
    }
    score += evaluate_mobility(state);
    if (is_king_in_check(state, state->side_to_move))
        score += (state->side_to_move == 0) ? -50 : 50;
    return (state->side_to_move == 0) ? score : -score;
}


/* -----------------------------------------------------------------------
 * Negamax + alpha-beta + Quiescence  (no TT)
 * ----------------------------------------------------------------------- */

int quiescence(GameState* state, int alpha, int beta, int depth) {
    int score = evaluate_position(state);

    if (depth <= 0) return score;
    if (score >= beta)   return beta;
    if (score > alpha)   alpha = score;

    MoveList list;
    generate_pseudo_legal_moves(state, &list);

    for (int i = 0; i < list.count; i++) {
        Move c = list.moves[i];
        if (state->board[c.to] == EMPTY && !c.promotion) continue;
        if (!is_legal(state, c)) continue;

        Undo undo           = make_move(state, c);
        int capture_score   = -quiescence(state, -beta, -alpha, depth - 1);
        unmake_move(state, c, undo);

        if (capture_score >= beta) return beta;
        if (capture_score > alpha) alpha = capture_score;
    }
    return alpha;
}

int negamax(GameState* state, int depth, int alpha, int beta, SearchInfo* info) {
    if (depth == 0) return quiescence(state, alpha, beta, 12);

    MoveList list;
    generate_pseudo_legal_moves(state, &list);

    if (list.count == 0) {
        if (is_king_in_check(state, state->side_to_move))
            return -20000 + (MAX_DEPTH - depth);
        return 0;
    }

    int legal_count = 0;
    bool in_check = is_king_in_check(state, state->side_to_move);

    // Null move pruning
    bool is_endgame = (abs(state->material_score) < 1300);
    if (!in_check && !is_endgame && depth >= 3) {
        state->side_to_move ^= 1;
        int prev_ep = state->en_passant_sq;
        state->en_passant_sq = -1;
        int R = (depth >= 6) ? 3 : 2;
        int null_score = -negamax(state, depth - 1 - R, -beta, -beta + 1, info);
        state->side_to_move ^= 1;
        state->en_passant_sq = prev_ep;
        if (null_score >= beta) return beta;
    }

    sort_moves(state, &list, depth, info);

    int  best_score = -INF_SCORE;
    Move best_move      = {-1, -1, '\0'};

    for (int i = 0; i < list.count; i++) {
        Move c            = list.moves[i];
        bool is_capture   = (state->board[c.to] != EMPTY);
        bool is_promotion = (c.promotion != '\0');

        Undo undo = make_move(state, c);
        if (is_king_in_check(state, state->side_to_move)) {
            unmake_move(state, c, undo);
            continue;
        }
        legal_count++;

        int reduction = 0;
        if (legal_count > 3 && depth >= 3 && !is_capture && !is_promotion && !in_check)
            reduction = (legal_count > 6) ? 2 : 1;

        int score;
        if (reduction > 0) {
            score = -negamax(state, depth - 1 - reduction, -alpha - 1, -alpha, info);
            if (score > alpha)
                score = -negamax(state, depth - 1, -beta, -alpha, info);
        } else {
            score = -negamax(state, depth - 1, -beta, -alpha, info);
        }

        unmake_move(state, c, undo);

        if (score > best_score) { best_score = score; best_move = c; }
        if (score > alpha)            alpha = score;

        if (alpha >= beta) {
            if (depth < MAX_DEPTH && undo.captured_piece == EMPTY) {
                if (!(info->killer_moves[depth][0].from == c.from &&
                      info->killer_moves[depth][0].to          == c.to)) {
                    info->killer_moves[depth][1] = info->killer_moves[depth][0];
                    info->killer_moves[depth][0] = c;
                }
            }
            info->history[c.from][c.to] += depth * depth;
            break;
        }
    }

    if (legal_count == 0) {
        if (is_king_in_check(state, state->side_to_move))
            return -20000 + (MAX_DEPTH - depth);
        return 0;
    }

    return best_score;
}

Move find_best_move(GameState* state, int max_depth) {
    SearchInfo info;
    for (int d = 0; d < MAX_DEPTH; d++) {
        info.killer_moves[d][0].from = info.killer_moves[d][0].to = -1;
        info.killer_moves[d][1].from = info.killer_moves[d][1].to = -1;
    }
    for (int i = 0; i < 64; i++)
        for (int j = 0; j < 64; j++)
            info.history[i][j] = 0;

    MoveList list;
    generate_pseudo_legal_moves(state, &list);
    filter_legal_moves(state, &list);
    if (list.count == 0) return (Move){-1, -1, '\0'};

    Move best = list.moves[0];

    for (int depth = 1; depth <= max_depth; depth++) {
        clock_t start_ms = clock();

        Move iter_best_move = list.moves[0];
        int  best_score = -INF_SCORE;
        int  alpha_root     = -INF_SCORE;

        sort_moves(state, &list, depth, &info);

        for (int i = 0; i < list.count; i++) {
            Move c          = list.moves[i];
            Undo undo = make_move(state, c);
            int score       = -negamax(state, depth - 1, -INF_SCORE, -alpha_root, &info);
            unmake_move(state, c, undo);
            if (score > best_score) {
                best_score = score;
                iter_best_move = c;
                alpha_root     = score;
            }
        }

        clock_t end_ms = clock();
        best = iter_best_move;
        long long millis = (long long)(end_ms - start_ms) * 1000 / CLOCKS_PER_SEC;

        char notation[6];
        printf("  depth %2d : %s  (%+d)",
               depth, move_to_string(best, notation), best_score);
        printf("    time: %lld ms\n", millis);

        if (best_score >= 20000 - MAX_DEPTH) {
            printf("  -> Mate found, stopping search.\n");
            break;
        }
    }

    return best;
}


/* -----------------------------------------------------------------------
 * Game loop (interactive mode)
 * ----------------------------------------------------------------------- */

void game_loop(char* fen, int depth, int ai_color) {
    GameState state;
    load_fen(&state, fen);

    printf("\n");
    print_board(&state);

    while (true) {
        if (state.side_to_move == ai_color) {
            printf("\nAI's turn (%s)\n", ai_color == 0 ? "White" : "Black");
            Move ai_move = find_best_move(&state, depth);

            if (ai_move.from == -1) {
                printf(is_king_in_check(&state, state.side_to_move) ?
                       "Checkmate! %s wins.\n" : "Draw by stalemate!\n",
                       ai_color == 0 ? "Black" : "White");
                break;
            }

            char notation[6];
            printf("AI plays: %s\n\n", move_to_string(ai_move, notation));
            make_move(&state, ai_move);
            print_board(&state);
        } else {
            printf("\nPlayer's turn (%s). Enter your move (e.g. e2e4): ",
                   ai_color == 0 ? "Black" : "White");

            char input[6];
            if (scanf("%5s", input) != 1) break;

            Move player_move = string_to_move(input);
            if (!is_legal(&state, player_move)) {
                printf("Invalid move!\n");
                continue;
            }

            make_move(&state, player_move);
            printf("\n");
            print_board(&state);
        }

        if (is_checkmate(&state)) {
            printf("\nCheckmate! %s wins.\n", state.side_to_move == 0 ? "Black" : "White");
            break;
        }
    }
}

void solve_puzzle(char* fen, int depth) {
    GameState state;
    load_fen(&state, fen);

    print_board(&state);
    printf("\nSide to move: %s\n", state.side_to_move == 0 ? "white" : "black");
    printf("Searching at depth %d...\n", depth);

    Move solution = find_best_move(&state, depth);

    if (solution.from == -1) { printf("\nNo move found!\n"); return; }

    char notation[6];
    printf("\nSolution: %s\n", move_to_string(solution, notation));
    make_move(&state, solution);
    printf("\nAfter the move:\n");
    print_board(&state);
}


/* -----------------------------------------------------------------------
 * UCI protocol
 * ----------------------------------------------------------------------- */

static GameState g_state;
static bool      g_stop      = false;
static long long g_start_ms  = 0;
static long long g_limit_ms = 0;
static long long g_nodes     = 0;

long long current_time_ms() {
#ifdef _WIN32
    LARGE_INTEGER frequency, counter;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&counter);
    return (long long)(counter.QuadPart * 1000 / frequency.QuadPart);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
#endif
}

int quiescence_uci(GameState* state, int alpha, int beta, int depth) {
    if (g_stop) return 0;
    g_nodes++;
    if ((g_nodes & 1023) == 0) {
        if (g_limit_ms > 0 && current_time_ms() - g_start_ms >= g_limit_ms)
            g_stop = true;
    }
    if (g_stop) return 0;

    int score = evaluate_position(state);

    if (depth <= 0) return score;
    if (score >= beta)   return beta;
    if (score > alpha)   alpha = score;

    MoveList list;
    generate_pseudo_legal_moves(state, &list);

    for (int i = 0; i < list.count; i++) {
        if (g_stop) break;
        Move c = list.moves[i];
        if (state->board[c.to] == EMPTY && !c.promotion) continue;

        int color = piece_color(state->board[c.from]);
        int gain = piece_value(state->board[c.to]);
        if (score + gain + 100 < alpha) continue;

        Undo undo = make_move(state, c);
        if (is_king_in_check(state, color)) {
            unmake_move(state, c, undo);
            continue;
        }
        int capture_score = -quiescence_uci(state, -beta, -alpha, depth - 1);
        unmake_move(state, c, undo);

        if (capture_score >= beta) return beta;
        if (capture_score > alpha) alpha = capture_score;
    }
    return alpha;
}

int negamax_uci(GameState* state, int depth, int alpha, int beta, SearchInfo* info) {
    g_nodes++;
    if ((g_nodes & 1023) == 0) {
        if (g_limit_ms > 0 && current_time_ms() - g_start_ms >= g_limit_ms)
            g_stop = true;
    }
    if (g_stop) return 0;

    if (depth == 0) return quiescence_uci(state, alpha, beta, 12);

    MoveList list;
    generate_pseudo_legal_moves(state, &list);

    if (list.count == 0) {
        if (is_king_in_check(state, state->side_to_move))
            return -20000 + (MAX_DEPTH - depth);
        return 0;
    }

    int  legal_count = 0;
    bool in_check  = is_king_in_check(state, state->side_to_move);

    // Null move pruning
    bool is_endgame = (abs(state->material_score) < 1300);
    if (!in_check && !is_endgame && depth >= 3 && !g_stop) {
        state->side_to_move ^= 1;
        int prev_ep = state->en_passant_sq;
        state->en_passant_sq = -1;
        int R = (depth >= 6) ? 3 : 2;
        int null_score = -negamax_uci(state, depth - 1 - R, -beta, -beta + 1, info);
        state->side_to_move ^= 1;
        state->en_passant_sq = prev_ep;
        if (!g_stop && null_score >= beta) return beta;
    }

    sort_moves(state, &list, depth, info);

    int  best_score = -INF_SCORE;
    Move best_move      = {-1, -1, '\0'};

    for (int i = 0; i < list.count; i++) {
        if (g_stop) break;
        Move c             = list.moves[i];
        bool is_capture    = (state->board[c.to] != EMPTY);
        bool is_promotion = (c.promotion != '\0');

        int color = piece_color(state->board[c.from]);
        Undo undo = make_move(state, c);
        if (is_king_in_check(state, color)) {
            unmake_move(state, c, undo);
            continue;
        }
        legal_count++;

        int reduction = 0;
        if (legal_count > 3 && depth >= 3 && !is_capture && !is_promotion && !in_check)
            reduction = (legal_count > 6) ? 2 : 1;

        int score;
        if (reduction > 0) {
            score = -negamax_uci(state, depth - 1 - reduction, -alpha - 1, -alpha, info);
            if (!g_stop && score > alpha)
                score = -negamax_uci(state, depth - 1, -beta, -alpha, info);
        } else {
            score = -negamax_uci(state, depth - 1, -beta, -alpha, info);
        }

        unmake_move(state, c, undo);

        if (score > best_score) { best_score = score; best_move = c; }
        if (score > alpha)            alpha = score;

        if (alpha >= beta) {
            if (undo.captured_piece == EMPTY) {
                if (!(info->killer_moves[depth][0].from == c.from &&
                      info->killer_moves[depth][0].to          == c.to)) {
                    info->killer_moves[depth][1] = info->killer_moves[depth][0];
                    info->killer_moves[depth][0] = c;
                }
            }
            info->history[c.from][c.to] += depth * depth;
            break;
        }
    }

    if (legal_count == 0) {
        if (is_king_in_check(state, state->side_to_move))
            return -20000 + (MAX_DEPTH - depth);
        return 0;
    }

    return best_score;
}

Move uci_search(int max_depth, long long limit_ms) {
    SearchInfo info;
    for (int d = 0; d < MAX_DEPTH; d++)
        info.killer_moves[d][0] = info.killer_moves[d][1] = (Move){-1, -1, '\0'};
    memset(info.history, 0, sizeof(info.history));

    g_start_ms  = current_time_ms();
    g_limit_ms = limit_ms;
    g_nodes     = 0;
    g_stop      = false;

    MoveList list;
    generate_pseudo_legal_moves(&g_state, &list);
    filter_legal_moves(&g_state, &list);
    if (list.count == 0) return (Move){-1, -1, '\0'};

    Move best = list.moves[0];

    for (int prof = 1; prof <= max_depth && !g_stop; prof++) {
        if (limit_ms > 0 && current_time_ms() - g_start_ms > limit_ms * 60 / 100)
            break;

        int  best_score = -INF_SCORE;
        Move iter_best_move = list.moves[0];

        sort_moves(&g_state, &list, prof, &info);

        for (int i = 0; i < list.count && !g_stop; i++) {
            Move c          = list.moves[i];
            Undo undo = make_move(&g_state, c);
            int score       = -negamax_uci(&g_state, prof - 1, -INF_SCORE, INF_SCORE, &info);
            unmake_move(&g_state, c, undo);
            if (!g_stop && score > best_score) {
                best_score = score;
                iter_best_move = c;
            }
        }

        if (!g_stop) {
            best = iter_best_move;
            long long elapsed = current_time_ms() - g_start_ms;
            long long nps     = elapsed > 0 ? g_nodes * 1000 / elapsed : 0;
            char pv[6];
            if (abs(best_score) >= 19000) {
                int mate_in = (20000 - abs(best_score) + 1) / 2;
                printf("info depth %d score mate %d nodes %lld time %lld nps %lld pv %s\n",
                       prof, best_score > 0 ? mate_in : -mate_in,
                       g_nodes, elapsed, nps, move_to_string(best, pv));
            } else {
                printf("info depth %d score cp %d nodes %lld time %lld nps %lld pv %s\n",
                       prof, best_score,
                       g_nodes, elapsed, nps, move_to_string(best, pv));
            }
            fflush(stdout);
        }
    }
    return best;
}


void handle_uci() {
    printf("id name JP_NoTT 1.0\n");
    printf("id author JP\n");
    printf("uciok\n");
    fflush(stdout);
}

void handle_isready() {
    printf("readyok\n");
    fflush(stdout);
}

void handle_ucinewgame() {
    init_game(&g_state);
}

void handle_position(const char* line) {
    const char* ptr = line + 9;

    if (strncmp(ptr, "startpos", 8) == 0) {
        init_game(&g_state);
        ptr += 8;
    } else if (strncmp(ptr, "fen", 3) == 0) {
        ptr += 4;
        const char* moves_ptr = strstr(ptr, " moves");
        if (moves_ptr) {
            char fen_buf[128];
            int len = (int)(moves_ptr - ptr);
            if (len >= 128) len = 127;
            strncpy(fen_buf, ptr, len);
            fen_buf[len] = '\0';
            load_fen(&g_state, fen_buf);
            ptr = moves_ptr;
        } else {
            char fen_buf[128];
            strncpy(fen_buf, ptr, 127);
            fen_buf[127] = '\0';
            load_fen(&g_state, fen_buf);
            return;
        }
    }

    const char* mv_ptr = strstr(ptr, "moves");
    if (mv_ptr) {
        mv_ptr += 5;
        while (*mv_ptr == ' ') mv_ptr++;
        char mv[6];
        while (sscanf(mv_ptr, "%5s", mv) == 1) {
            Move c = string_to_move(mv);
            if (is_legal(&g_state, c)) make_move(&g_state, c);
            mv_ptr += strlen(mv);
            while (*mv_ptr == ' ') mv_ptr++;
        }
    }
}

void handle_go(const char* line) {
    int wtime = -1, btime = -1, winc = 0, binc = 0;
    int movetime = -1, depth = 6, movestogo = 30;
    bool infinite = false;

    const char* tok;
    if (strstr(line, "infinite"))          infinite  = true;
    if ((tok = strstr(line, "depth")))     depth     = atoi(tok + 6);
    if ((tok = strstr(line, "movetime")))  movetime  = atoi(tok + 9);
    if ((tok = strstr(line, "wtime")))     wtime     = atoi(tok + 6);
    if ((tok = strstr(line, "btime")))     btime     = atoi(tok + 6);
    if ((tok = strstr(line, "winc")))      winc      = atoi(tok + 5);
    if ((tok = strstr(line, "binc")))      binc      = atoi(tok + 5);
    if ((tok = strstr(line, "movestogo"))) movestogo = atoi(tok + 10);

    long long limit_ms = 0;

    if (infinite) {
        limit_ms = 0;
        depth     = MAX_DEPTH;
    } else if (movetime > 0) {
        limit_ms = movetime - 50;
        depth     = MAX_DEPTH;
    } else {
        int time_left = (g_state.side_to_move == 0) ? wtime : btime;
        int increment     = (g_state.side_to_move == 0) ? winc : binc;
        if (time_left > 0) {
            long long budget = time_left / (movestogo + 2) + increment / 2;
            if (budget < 50)                budget = 50;
            if (budget > time_left / 3) budget = time_left / 3;
            limit_ms = budget;
        } else {
            limit_ms = 3000;
        }
        depth = MAX_DEPTH;
    }

    Move best = uci_search(depth, limit_ms);

    if (best.from == -1) {
        printf("bestmove 0000\n");
    } else {
        char buf[6];
        printf("bestmove %s\n", move_to_string(best, buf));
    }
    fflush(stdout);
}

void handle_stop() {
    g_stop = true;
}

void uci_loop() {
    char line[4096];
    setbuf(stdout, NULL);
    setbuf(stdin,  NULL);

    while (fgets(line, sizeof(line), stdin)) {
        line[strcspn(line, "\r\n")] = 0;

        if      (strcmp(line, "uci")          == 0) handle_uci();
        else if (strcmp(line, "isready")       == 0) handle_isready();
        else if (strcmp(line, "ucinewgame")    == 0) handle_ucinewgame();
        else if (strncmp(line, "position", 8) == 0) handle_position(line);
        else if (strncmp(line, "go", 2)        == 0) handle_go(line);
        else if (strcmp(line, "stop")          == 0) handle_stop();
        else if (strcmp(line, "quit")          == 0) break;
    }
}


/* -----------------------------------------------------------------------
 * main
 * ----------------------------------------------------------------------- */

int main() {
    init_game(&g_state);
    uci_loop();
    return 0;
}