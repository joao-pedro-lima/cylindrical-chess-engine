// TODO(bug 5): this engine is a hybrid, not a clean classical engine:
//   - generate_pseudo_legal_moves stops at the board edges (classical), but
//     is_square_attacked wraps the columns around (cylindrical), so check,
//     legality and castling are judged as if the a- and h-files touched;
//   - castling also requires the rook's corner (and b1/b8 for queenside) to be
//     unattacked, and does not check that the rook is still on its corner;
//   - none of the step 7 fixes of ARCHITECTURE.md are here: capturing a rook
//     on its corner keeps the castling right, en passant is not a capture for
//     quiescence / LMR / move ordering, the TT drops the promotion of the best
//     move, game_phase is negative at the start, null-move pruning tests the
//     material balance instead of game_phase, negamax tests the wrong king
//     after make_move, uci_search does not search the previous best move
//     first, `go depth N` is ignored, isready clears the TT, and the unused
//     variables gain / undo are still here.

#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L   // clock_gettime (POSIX wall clock)
#endif

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <math.h>
#ifdef _WIN32
#include <windows.h>   // QueryPerformanceCounter (wall clock)
#endif


/* -----------------------------------------------------------------------
 * Constants
 * ----------------------------------------------------------------------- */

#define TT_SIZE        1048576   // 2^20 entries — good memory/performance trade-off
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

// Kind of bound stored in the TT
typedef enum { EXACT, LOWER_BOUND, UPPER_BOUND } BoundType;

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
    int prev_en_passant_sq;       // En passant square before the move (-1 if not available)
    int ep_captured_pawn_sq;    // Square of the pawn captured en passant (if applicable)
    uint64_t hash;   // snapshot for O(1) restore
} Undo;

typedef struct {
    uint64_t  zobrist_key;
    int       depth;
    int       score;
    BoundType bound_type;
    int       move_from;
    int       move_to;
} TTEntry;

typedef struct {
    char     board[64];
    int      side_to_move;
    int      castle_white_kingside;
    int      castle_white_queenside;
    int      castle_black_kingside;
    int      castle_black_queenside;
    int      white_king_sq;
    int      black_king_sq;
    int      material_score;
    int      en_passant_sq;
    uint64_t hash;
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

TTEntry transposition_table[TT_SIZE];

uint64_t zobrist_pieces[12][64];
uint64_t zobrist_castling[4];
uint64_t zobrist_white_to_move;
uint64_t zobrist_en_passant[8];

// Precomputed LMR reduction table [depth][move_index]
int lmr_table[MAX_DEPTH][MAX_MOVES];

void init_lmr() {
    for (int d = 1; d < MAX_DEPTH; d++)
        for (int m = 1; m < MAX_MOVES; m++) {
            double r = log((double)d) * log((double)m) / 2.0;
            lmr_table[d][m] = (int)r;
        }
    // depth=0 or move=0 → no reduction
    for (int i = 0; i < MAX_DEPTH; i++) lmr_table[i][0] = 0;
    for (int i = 0; i < MAX_MOVES;      i++) lmr_table[0][i] = 0;
}


/* -----------------------------------------------------------------------
 * Basic utilities
 * ----------------------------------------------------------------------- */

// TODO(bug 5): this is the old rand64 that step 9 replaced in src/core/util.c:
// the four rand() values overlap (XOR, shifts 15 apart, rand() gives 31 bits on
// Linux), and on Windows (15-bit rand()) bits 60 to 63 are always 0.
uint64_t rand64() {
    return ((uint64_t)rand() << 45) ^ ((uint64_t)rand() << 30)
         ^ ((uint64_t)rand() << 15) ^ rand();
}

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

// 0 = white, 1 = black, -1 = empty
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

int piece_index(char piece) {
    switch(piece) {
        case 'P': return 0; case 'N': return 1; case 'B': return 2;
        case 'R': return 3; case 'Q': return 4; case 'K': return 5;
        case 'p': return 6; case 'n': return 7; case 'b': return 8;
        case 'r': return 9; case 'q': return 10; case 'k': return 11;
        default:  return -1;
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
 * Zobrist hashing
 *
 * Idea: assign a random 64-bit key to each (piece, square) pair.
 * The position hash = XOR of all active keys.
 * Updated incrementally in O(1) on every move (XOR is self-inverse).
 * ----------------------------------------------------------------------- */

// TODO(bug 5): (rand64() << 32) | rand64() joins two overlapping numbers with |,
// so bits 32 to 63 of every key are 1 three times out of four (undone in the
// modular engine by step 9 of ARCHITECTURE.md).
void init_zobrist() {
    memset(transposition_table, 0, sizeof(transposition_table));
    srand(12345);  // fixed seed → reproducible games

    for (int type = 0; type < 12; type++)
        for (int sq_index = 0; sq_index < 64; sq_index++)
            zobrist_pieces[type][sq_index] = (rand64() << 32) | rand64();

    for (int i = 0; i < 4; i++)
        zobrist_castling[i] = (rand64() << 32) | rand64();

    zobrist_white_to_move = (rand64() << 32) | rand64();
    for (int col = 0; col < 8; col++)
        zobrist_en_passant[col] = (rand64() << 32) | rand64();
}

// Full computation from scratch (only used at init)
uint64_t compute_hash(GameState* state) {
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

/* -----------------------------------------------------------------------
 * Transposition table
 * ----------------------------------------------------------------------- */

// TODO(bug 5): the entry has no promotion, so best_move->promotion is never set.
bool tt_probe(uint64_t key, int depth, int alpha, int beta, int* found_score, Move* best_move){
    TTEntry entry = transposition_table[key % TT_SIZE];

    if (entry.zobrist_key == key && entry.move_from >= 0) {
        best_move->from = entry.move_from;
        best_move->to         = entry.move_to;
    }

    if (entry.zobrist_key == key && entry.depth >= depth) {
        if (entry.bound_type == EXACT)                               { *found_score = entry.score; return true; }
        if (entry.bound_type == LOWER_BOUND && entry.score >= beta)  { *found_score = entry.score; return true; }
        if (entry.bound_type == UPPER_BOUND && entry.score <= alpha) { *found_score = entry.score; return true; }
    }
    return false;
}

void tt_store(uint64_t key, int depth, int score, BoundType bound_type, Move best_move){
    if (best_move.from < 0) {
        // No move to store, so we can avoid overwriting an entry that has a valid move
        return;
    }
    int index      = key % TT_SIZE;
    TTEntry* e     = &transposition_table[index];

    // Replace if empty, same position, or deeper search
    if (e->zobrist_key == 0 || e->zobrist_key == key || depth >= e->depth) {
        e->zobrist_key = key;
        e->depth       = depth;
        e->score       = score;
        e->bound_type  = bound_type;
        e->move_from = best_move.from;
        e->move_to     = best_move.to;
    }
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
    state->white_king_sq    = 60;  // e1
    state->black_king_sq    = 4;   // e8
    state->en_passant_sq = -1; // No en passant square at the start

    state->material_score = 0;
    for (int i = 0; i < 64; i++)
        state->material_score += piece_value(state->board[i]);
    state->hash = compute_hash(state);
}

void load_fen(GameState* state, char* fen) {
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
 *
 * make_move modifies the state in place and returns an Undo record.
 * unmake_move restores the state exactly (no copy of the whole board).
 * The Zobrist hash is updated incrementally (XOR on each change).
 * ----------------------------------------------------------------------- */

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
    // TODO(bug 2): piece_index returns -1 for an empty square and this XOR (like
    // the ones for the en passant pawn, the destination, the promotion and the
    // castling rook below) does not check it. It happens when handle_position
    // forces a move from an empty square, or when castling with a rook that was
    // captured on its corner (the castling right is kept, see bug 5).
    new_hash ^= zobrist_pieces[piece_index(moved_piece)][move.from];

    // Capture
    if (undo.captured_piece != EMPTY) {
        int capture_idx = piece_index(undo.captured_piece);
        if (capture_idx >= 0) new_hash ^= zobrist_pieces[capture_idx][move.to];
        state->material_score -= piece_value(undo.captured_piece);
    }


    if ((moved_piece == 'P' || moved_piece == 'p')
        && undo.captured_piece == EMPTY
        && move.to == state->en_passant_sq
        && COL_OF(move.to) != COL_OF(move.from))
        {
        int pawn_sq  = move.to + ((moved_piece == 'P') ? 8 : -8);
        char captured_pawn = state->board[pawn_sq];
        undo.ep_captured_pawn_sq = pawn_sq;
        new_hash ^= zobrist_pieces[piece_index(captured_pawn)][pawn_sq];
        state->material_score -= piece_value(captured_pawn);
        state->board[pawn_sq] = EMPTY;
    }

    // Place the piece on the destination square
    new_hash ^= zobrist_pieces[piece_index(moved_piece)][move.to];

    char final_piece = moved_piece;
    if (move.promotion) {
        final_piece = (piece_color(moved_piece) == 0)
                       ? to_upper(move.promotion)
                       : to_lower(move.promotion);
        new_hash ^= zobrist_pieces[piece_index(moved_piece)][move.to];
        new_hash ^= zobrist_pieces[piece_index(final_piece)][move.to];
        state->material_score += piece_value(final_piece) - piece_value(moved_piece);
    }

    // Update castling rights if a key piece moves
    // TODO(bug 5): capturing a rook on its corner does not remove that castling right.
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

    // Castling: also move the rook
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
        new_hash ^= zobrist_pieces[piece_index(undo.castle_rook_piece)][undo.castle_rook_from];
        new_hash ^= zobrist_pieces[piece_index(undo.castle_rook_piece)][undo.castle_rook_to];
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


/* -----------------------------------------------------------------------
 * Attack detection
 * ----------------------------------------------------------------------- */

// Returns true if target_sq is attacked by attacker_color
// TODO(bug 5): columns are taken modulo 8 here (cylindrical geometry), while
// generate_pseudo_legal_moves uses normal board edges.
bool is_square_attacked(const GameState* state, int target_sq, int attacker_color) {
    int target_row = ROW_OF(target_sq);
    int target_col  = COL_OF(target_sq);

    // Pawns
    // TODO(bug 17): target_row + pawn_dir is not bounds-checked. For a square on
    // rank 1 attacked by white it is row 8 (board[64..71], past the board), and
    // for a square on rank 8 attacked by black it is row -1 (board[-8..-1],
    // before the start of GameState): out-of-bounds reads. Same code in
    // src/movegen/cylindrical.c.
    char pawn    = (attacker_color == 0) ? 'P' : 'p';
    int  pawn_dir = (attacker_color == 0) ? 1 : -1; // Direction the pawn attacks from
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
    for (int dl = -1; dl <= 1; dl++) {
        for (int dc = -1; dc <= 1; dc++) {
            if (dl == 0 && dc == 0) continue;
            int l = target_row + dl, c = target_col + dc;
            if (l >= 0 && l < 8 && c >= -8 && c < 16)
                if (state->board[SQUARE(l, ((c % 8) + 8) % 8)] == king) return true;
        }
    }
    // Rooks / Queens (rows and columns)
    char rook = (attacker_color == 0) ? 'R' : 'r';
    char queen = (attacker_color == 0) ? 'Q' : 'q';
    int directions[4][2] = {{-1,0},{1,0},{0,-1},{0,1}}; // Up, Down, Left, Right
    for (int d = 0; d < 4; d++) {
        int dl = directions[d][0], dc = directions[d][1];
        for (int step = 1; step < 8; step++) {
            int l = target_row + dl * step;
            int c = target_col + dc * step;
            if (l < 0 || l >= 8 || c < -8 || c >= 16) break; // Off the board
            char encountered_piece = state->board[SQUARE(l, ((c % 8) + 8) % 8)];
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
        int dl = diagonal_directions[d][0], dc = diagonal_directions[d][1];
        for (int step = 1; step < 8; step++) {
            int l = target_row + dl * step;
            int c = target_col + dc * step;
            if (l < 0 || l >= 8 || c < -8 || c >= 16) break; // Off the board
            char encountered_piece = state->board[SQUARE(l, ((c % 8) + 8) % 8)];
            if (encountered_piece != EMPTY) {
                if (encountered_piece == bishop || encountered_piece == queen) return true;
                break; // Blocked by a non-attacking piece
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


// TODO(bug 1): only checks the squares, the colors and king safety, not that the
// piece can actually move like that (e2e5 is "legal"). Used by
// filter_legal_moves, quiescence, handle_position and the human input of game_loop.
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
            // Castling
            // TODO(bug 5): the rook's corner (h1/a1/h8/a8) and b1/b8 must also be
            // unattacked here, which normal rules do not require, attacks are
            // detected with the wrap-around, and the rook itself is not checked.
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

void filter_legal_moves(GameState* state, MoveList* list) {
    int nb = 0;
    for (int i = 0; i < list->count; i++)
        if (is_legal(state, list->moves[i]))
            list->moves[nb++] = list->moves[i];
    list->count = nb;
}


/* -----------------------------------------------------------------------
 * Move ordering
 *
 * Order: TT move > MVV-LVA captures > killer moves > history
 * Good ordering shrinks the search tree considerably.
 * TODO(bug 5): en passant is not seen as a capture, and the TT move is matched
 * on from/to only (all four promotions of the same pawn move match it).
 * ----------------------------------------------------------------------- */

int move_order_score(GameState* state, Move move, int depth, SearchInfo* info, Move tt_best_move)
{
    if (tt_best_move.from == move.from && tt_best_move.to == move.to)
        return 100000;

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

// Selection sort (short list, zero allocation)
void sort_moves(GameState* state, MoveList* list, int depth, SearchInfo* info, Move tt_best_move)
{
    for (int i = 0; i < list->count - 1; i++) {
        int best_idx   = i;
        int best_score = move_order_score(state, list->moves[i], depth, info, tt_best_move);
        for (int j = i + 1; j < list->count; j++) {
            int s = move_order_score(state, list->moves[j], depth, info, tt_best_move);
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
    // 0 = opening/middlegame, 256 = endgame
    // TODO(bug 5): the full set of pieces is worth 24, not 16, and the result is
    // not clamped, so the phase is -128 at the start (negative until 8 points of
    // material have left the board).
    int material = 0;
    for (int i = 0; i < 64; i++) {
        char p = state->board[i];
        if (p != EMPTY)
            material += phase_value(p);
    }

    return (256 * (16 - material)) / 16;
}

int pst_score(char piece, int sq_index,int phase) {
    // Black uses the mirrored table (square ^= 56)
    int sq = (piece_color(piece) == 1) ? (sq_index ^ 56) : sq_index;
    int sign = (piece_color(piece) == 0) ? 1 : -1;
    if (piece == 'P' || piece == 'p') return sign * (PST_PAWN[sq]);
    if (piece == 'N' || piece == 'n') return sign * (PST_KNIGHT[sq]);
    if (piece == 'B' || piece == 'b') return sign * (PST_BISHOP[sq]);
    if (piece == 'R' || piece == 'r') return sign * (PST_ROOK[sq]);
    if (piece == 'Q' || piece == 'q') return sign * (PST_QUEEN[sq]);
    if (piece == 'K' || piece == 'k') return sign * ((PST_KING_MIDGAME[sq] * (256 - phase) + PST_KING_ENDGAME[sq] * (phase))/256);

    return 0;
}

// Mobility weight per piece (in centipawns per available move)
static const int MOBILITY_WEIGHT[] = {
    0,   // P — pawns do not count (their mobility = structure)
    4,   // N — knight is very sensitive to mobility
    3,   // B — bishop, same
    2,   // R — rook, less critical
    1,   // Q — the queen always has squares, not very discriminating
    0    // K — the king does not count
};

int piece_mobility(const GameState* state, int sq_index) {
    char piece = state->board[sq_index];
    if (piece == EMPTY) return 0;

    char type = to_lower(piece);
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



// Score from the side to move's point of view (Negamax convention)
int evaluate_position(GameState* state) {
    int score = state->material_score;

    int phase = game_phase(state);
    //PST
    for (int i = 0; i < 64; i++) {
        char piece = state->board[i];
        if (piece != EMPTY)
            score += pst_score(piece, i,phase);
    }

    //Mobility
    score += evaluate_mobility(state);



    if (is_king_in_check(state, state->side_to_move))
        score += (state->side_to_move == 0) ? -50 : 50;

    return (state->side_to_move == 0) ? score : -score;
}


/* -----------------------------------------------------------------------
 * Negamax + alpha-beta + Quiescence
 * ----------------------------------------------------------------------- */

int quiescence(GameState* state, int alpha, int beta,int depth) {
    int score = evaluate_position(state);

    if (depth <= 0) return score;

    if (score >= beta) return beta;
    if (score > alpha)  alpha = score;

    MoveList list;
    generate_pseudo_legal_moves(state, &list);

    for (int i = 0; i < list.count; i++) {
        Move c = list.moves[i];
        if (state->board[c.to] == EMPTY && !c.promotion) continue;    // filter before playing

        if (!is_legal(state, c)) continue;  // filter after the move (exposes the king)
        int gain = piece_value(state->board[c.to]);

        Undo undo = make_move(state, c);
        
        int capture_score = -quiescence(state, -beta, -alpha,depth-1);
        unmake_move(state, c, undo);

        if (capture_score >= beta) return beta;
        if (capture_score > alpha) alpha = capture_score;
    }

    return alpha;
}

int negamax(GameState* state, int depth, int alpha, int beta, SearchInfo* info) {
    uint64_t key     = state->hash;
    int original_alpha = alpha;

    int cached_score;
    Move tt_move = {-1, -1};
    if (tt_probe(key, depth, alpha, beta, &cached_score, &tt_move))
        return cached_score;

    if (depth == 0) return quiescence(state, alpha, beta,12);

    MoveList list;
    generate_pseudo_legal_moves(state, &list);

    if (list.count == 0) {
        if (is_king_in_check(state, state->side_to_move))
            return -20000 + (MAX_DEPTH - depth);            // fastest mate
        return 0;  // stalemate
    }

    int legal_count = 0;

    sort_moves(state, &list, depth, info, tt_move);

    int best_score = -INF_SCORE;
    Move best_move = {-1, -1, '\0'};

    bool in_check = is_king_in_check(state, state->side_to_move);

    //Null move pruning    
    
    // TODO(bug 5): material_score is the material balance (white - black, kings
    // included), not the amount of material, so this "endgame" test is true in
    // any balanced position: null-move pruning only runs when one side is
    // 13 pawns ahead. Step 7 uses game_phase instead.
    bool is_endgame = (abs(state->material_score) < 1300);
    if (!in_check && !is_endgame && depth >= 3) {
        state->side_to_move ^= 1;
        state->hash ^= zobrist_white_to_move;
        int prev_ep = state->en_passant_sq;
        if (prev_ep != -1) {
            state->hash ^= zobrist_en_passant[COL_OF(prev_ep)];
            state->en_passant_sq = -1;
        }
        int R = (depth >= 6) ? 3 : 2;
        int null_score = -negamax(state, depth - 1 - R, -beta, -beta + 1, info);
        state->side_to_move ^= 1;
        state->hash ^= zobrist_white_to_move;
        state->en_passant_sq = prev_ep;
        if (prev_ep != -1)
            state->hash ^= zobrist_en_passant[COL_OF(prev_ep)];
        if (null_score >= beta)
            return beta;
    }
    

    for (int i = 0; i < list.count; i++) {
        Move c         = list.moves[i];
        bool is_capture = (state->board[c.to] != EMPTY);
        bool is_promotion = (c.promotion != '\0');

        Undo undo = make_move(state, c);
        // TODO(bug 5): make_move has already switched sides, so this tests the
        // opponent's king, not the king of the side that moved (negamax_uci
        // gets it right with the color of the moved piece).
        if (is_king_in_check(state, state->side_to_move)) {
            unmake_move(state, c, undo);
            continue;
        }
        legal_count++;

        int reduction = 0;
        if (legal_count > 2
            && depth >= 2
            && !is_capture
            && !is_promotion
            && !in_check)
        {
            reduction = lmr_table[depth][legal_count];
            if (reduction < 1) reduction = 1;
            if (reduction > depth - 1) reduction = depth - 1;

            // History adjustments
            int history_score = info->history[c.from][c.to];
            if (history_score > 2000) reduction--; // good history move → reduce less
            if (history_score < -2000) reduction++; // bad history move → reduce more
            if (reduction < 0) reduction = 0;
        }
        int score;
        if (reduction > 0){
            score = -negamax(state, depth - 1 - reduction, -alpha - 1, -alpha, info);
            if (score > alpha)
                score = -negamax(state, depth - 1, -beta, -alpha, info);
        } else {
            score = -negamax(state, depth - 1, -beta, -alpha , info);
        }

        unmake_move(state, c, undo);

        if (score > best_score) { best_score = score; best_move = c; }
        if (score > alpha)            alpha = score;


        if (alpha >= beta) {
            // Beta cutoff: remember the killer move and the history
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

    BoundType bound_type = (best_score <= original_alpha) ? UPPER_BOUND
                         : (best_score >= beta)              ? LOWER_BOUND : EXACT;
    tt_store(key, depth, best_score, bound_type, best_move);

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

    // Iterative deepening: the result of each depth
    // improves the ordering of the next one through the TT
    for (int depth = 1; depth <= max_depth; depth++) {
        clock_t start_ms = clock();

        Move iter_best_move = list.moves[0];
        int  best_score = -INF_SCORE;

        Move tt_move = {-1, -1};
        int  cached_score;
        tt_probe(state->hash, depth, -INF_SCORE, INF_SCORE, &cached_score, &tt_move);
        sort_moves(state, &list, depth, &info, tt_move);

        int alpha_root = -INF_SCORE;

        for (int i = 0; i < list.count; i++) {
            Move c          = list.moves[i];
            Undo undo = make_move(state, c);
            int score       = -negamax(state, depth - 1, -INF_SCORE, -alpha_root, &info);
            unmake_move(state, c, undo);
            if (score > best_score) {
                best_score = score;
                iter_best_move = c;
                alpha_root     = score;  // tighten the window as we find better moves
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

            MoveList l;
            generate_pseudo_legal_moves(&state, &l);
        
            for (int i = 0; i < l.count; i++) {
                GameState copy = state;                     // work on a copy
                int color = piece_color(copy.board[l.moves[i].from]);
                Undo undo = make_move(&copy, l.moves[i]);
                if (is_king_in_check(&copy, color)) continue; // illegal, skip
                char notation[6];
                printf("  %s\n", move_to_string(l.moves[i], notation));
                // copy is discarded — original state is untouched
            }

            char input[6];
            if (scanf("%5s", input) != 1) break;

            Move player_move = string_to_move(input);
            // TODO(bug 1): is_legal accepts moves the piece cannot make (e.g. e2e5).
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

int quiescence_uci(GameState* state, int alpha, int beta,int depth) {
    // Hard stop — respect the UCI time limit
    if (g_stop) return 0;
    g_nodes++;
    if ((g_nodes & 1023) == 0) {
        if (g_limit_ms > 0 && current_time_ms() - g_start_ms >= g_limit_ms)
            g_stop = true;
    }
    if (g_stop) return 0;

    int score = evaluate_position(state);

    if (depth <= 0) return score;

    if (score >= beta) return beta;
    if (score > alpha)  alpha = score;

    MoveList list;
    generate_pseudo_legal_moves(state, &list);
    

    for (int i = 0; i < list.count; i++) {
        if (g_stop) break;             // <-- also check mid-loop
        Move c = list.moves[i];
        if (state->board[c.to] == EMPTY && !c.promotion) continue;

        int color = piece_color(state->board[c.from]);
        // TODO(bug 5): piece_value is signed (negative for black pieces) while
        // score is from the side to move's point of view, so when white captures,
        // gain is negative and the capture is pruned whenever score + gain + 100
        // < alpha (e.g. any capture of a black piece worth more than a pawn, since
        // alpha >= score here). src/search/search.c uses abs() (and 100 for en passant).
        int gain = piece_value(state->board[c.to]);
        if (score + gain + 100 < alpha) continue;  // prune: gain too small
        Undo undo = make_move(state, c);
        if (is_king_in_check(state, color)) {
            unmake_move(state, c, undo);
            continue;  // illegal move (king in check), ignore
        }
        int capture_score = -quiescence_uci(state, -beta, -alpha,depth-1);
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

    uint64_t key      = state->hash;
    int original_alpha = alpha;

    int cached_score;
    Move tt_move = {-1, -1};
    if (tt_probe(key, depth, alpha, beta, &cached_score, &tt_move))
        return cached_score;

    if (depth == 0) return quiescence_uci(state, alpha, beta,12);

    MoveList list;
    generate_pseudo_legal_moves(state, &list);

    if (list.count == 0) {
        if (is_king_in_check(state, state->side_to_move))
            return -20000 + (MAX_DEPTH - depth);
        return 0;
    }
    int legal_count = 0;

    sort_moves(state, &list, depth, info, tt_move);

    int best_score = -INF_SCORE;
    Move best_move = {-1, -1, '\0'};

    bool in_check = is_king_in_check(state, state->side_to_move);

    // TODO(bug 5): material balance instead of game_phase (see negamax).
    bool is_endgame = (abs(state->material_score) < 1300);
    if (!in_check && !is_endgame && depth >= 3 && !g_stop) {
        state->side_to_move ^= 1;
        state->hash ^= zobrist_white_to_move;
        int prev_ep = state->en_passant_sq;
        if (prev_ep != -1) {
            state->hash ^= zobrist_en_passant[COL_OF(prev_ep)];
            state->en_passant_sq = -1;
        }
        int R = (depth >= 6) ? 3 : 2;
        int null_score = -negamax_uci(state, depth - 1 - R, -beta, -beta + 1, info);
        state->side_to_move ^= 1;
        state->hash ^= zobrist_white_to_move;
        state->en_passant_sq = prev_ep;
        if (prev_ep != -1)
            state->hash ^= zobrist_en_passant[COL_OF(prev_ep)];
        if (!g_stop && null_score >= beta)
            return beta;
    }

    for (int i = 0; i < list.count; i++) {
        if (g_stop) break;
        Move c          = list.moves[i];
        bool is_capture = (state->board[c.to] != EMPTY);
        bool is_promotion = (c.promotion != '\0');

        int color = piece_color(state->board[c.from]);
        Undo undo = make_move(state, c);
        if (is_king_in_check(state, color)) {
            unmake_move(state, c, undo);
            continue;  // illegal move (king in check), ignore
        }
        legal_count++;

        int reduction = 0;
        if (legal_count > 2
            && depth >= 2
            && !is_capture
            && !is_promotion
            && !in_check)
        {
            reduction = lmr_table[depth][legal_count];
            if (reduction < 1) reduction = 1;
            if (reduction > depth - 1) reduction = depth - 1;

            // History adjustments
            int history_score = info->history[c.from][c.to];
            if (history_score > 2000) reduction--; // good history move → reduce less
            if (history_score < -2000) reduction++; // bad history move → reduce more
            if (reduction < 0) reduction = 0;
        }
        int score;
        if (reduction > 0){
            score = -negamax_uci(state, depth - 1 - reduction, -alpha - 1, -alpha, info);
            if (!g_stop && score > alpha)
                score = -negamax_uci(state, depth - 1, -beta, -alpha, info);
        } else {
            score = -negamax_uci(state, depth - 1, -beta, -alpha , info);
        }

        unmake_move(state, c, undo);

        if (score > best_score) { best_score = score; best_move = c; }
        if (score > alpha)            alpha = score;
        if (alpha >= beta) {
            if ( undo.captured_piece == EMPTY) {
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
    
    BoundType bound_type = (best_score <= original_alpha) ? UPPER_BOUND
                         : (best_score >= beta)              ? LOWER_BOUND : EXACT;
    if (!g_stop)
        tt_store(key, depth, best_score, bound_type, best_move);

    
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

    // TODO(bug 5): the previous iteration's best move is not searched first.
    for (int prof = 1; prof <= max_depth && !g_stop; prof++) {

        // Do not start a new depth if 60% of the budget is already used
        if (limit_ms > 0 && current_time_ms() - g_start_ms > limit_ms * 60 / 100)
            break;

        int best_score = -INF_SCORE;
        Move iter_best_move = list.moves[0];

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
                // TODO(bug 12): mate scores are 20000 - (MAX_DEPTH - remaining depth),
                // not 20000 - plies to mate, so this prints a wrong distance
                // (e.g. "mate 49" for a mate in 1 found at depth 3).
                // Same code in src/search/search.c.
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
    printf("id name JP 1.0\n");
    printf("id author JP\n");
    // TODO(bug 5): the Hash option is advertised, but there is no setoption
    // handler: the TT always has TT_SIZE entries.
    printf("option name Hash type spin default 64 min 1 max 1024\n");
    printf("uciok\n");
    fflush(stdout);
}

// TODO(bug 5): init_zobrist also clears the TT, so every "isready" empties it.
void handle_isready() {
    init_zobrist();
    printf("readyok\n");
    fflush(stdout);
}

void handle_ucinewgame() {
    init_game(&g_state);
    memset(transposition_table, 0, sizeof(transposition_table));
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
            Undo undo;
            // Play the move without checking legality to stay in sync
            // even if the move comes from a cylindrical board
            // TODO(bug 6): nothing checks the move before make_move. "0000"
            // (which tools/simulate_match.py puts in the move list after refusing
            // a king capture) gives from = to = 15 (h7) in string_to_move, so
            // make_move removes whatever stands on h7 (or indexes zobrist_pieces
            // with -1 if h7 is empty, bug 2) and passes the turn.
            if (is_legal(&g_state, c))
                make_move(&g_state, c);
            else {
                // Illegal move in classical chess (probably a wrap move):
                // force it through to keep the boards in sync
                make_move(&g_state, c);
            }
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

    // TODO(bug 5): every branch below sets depth = MAX_DEPTH, so "go depth N"
    // is ignored (without a clock it searches for the 3 s default budget).
    if (infinite) {
        limit_ms = 0;
        depth     = MAX_DEPTH;
    } else if (movetime > 0) {
        // TODO(bug 10): with movetime <= 50, limit_ms is <= 0, which means "no time
        // limit": the search runs to MAX_DEPTH. Same code in src/uci/uci.c.
        limit_ms = movetime - 50;   // 50 ms margin for overhead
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

// TODO(bug 8): the search runs in this same thread, so commands are only read
// between searches: "stop" cannot interrupt a search, and "go infinite"
// (no time limit, depth MAX_DEPTH) never returns in practice.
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

// ======================================================================================================================================
// PERFT — Legal node counting (move generation test)
// ======================================================================================================================================

// Recursively counts the number of legal positions at exactly `depth` plies.
// Used to validate move generation: reference values are known for each position.
uint64_t perft(GameState* state, int depth) {
    if (depth == 0) return 1;

    MoveList list;
    generate_pseudo_legal_moves(state, &list);

    uint64_t nodes = 0;
    for (int i = 0; i < list.count; i++) {
        int color = state->side_to_move;
        Undo undo = make_move(state, list.moves[i]);
        if (!is_king_in_check(state, color)) {
            nodes += perft(state, depth - 1);
        }
        unmake_move(state, list.moves[i], undo);
    }
    return nodes;
}

// Prints, for each depth from 1 to `max_depth`:
//   - the number of legal moves at the root (depth 1)
//   - the total number of nodes searched
//   - the elapsed time
void perft_divide(char* fen, int max_depth) {
    GameState state;
    load_fen(&state, fen);

    print_board(&state);
    printf("\nPerft — side to move: %s\n", state.side_to_move == 0 ? "white" : "black");
    printf("%-10s %-20s %-15s %s\n", "Depth", "Nodes", "Root moves", "Time");
    printf("------------------------------------------------------------\n");

    // Legal moves at the root (identical for every depth)
    MoveList root_moves;
    generate_pseudo_legal_moves(&state, &root_moves);
    filter_legal_moves(&state, &root_moves);
    int root_move_count = root_moves.count;

    for (int d = 1; d <= max_depth; d++) {
        clock_t start = clock();
        uint64_t nodes = perft(&state, d);
        clock_t end = clock();

        long long millis = (long long)(end - start) * 1000 / CLOCKS_PER_SEC;
        // TODO(bug 3): %llu for a uint64_t (-Wformat warning); PRIu64 from <inttypes.h>.
        printf("  %-8d %-20llu %-15d %lld ms\n", d, nodes, root_move_count, millis);
    }
    printf("------------------------------------------------------------\n");
}

/* -----------------------------------------------------------------------
 * main
 * ----------------------------------------------------------------------- */
// 
/*
int main() {
    init_zobrist();

    // Example: perft from the "Kiwipete" test position
    perft_divide("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 1 1", 6);

    // Or a normal game:
    // game_loop("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQ - 1 1", 9, 1);
    return 0;
}
//*/

//*
int main() {
    // UCI mode (used by tools/simulate_match.py)
    init_zobrist();
    init_lmr();
    uci_loop();
    return 0;
}
//*/

// Kasparov vs Deep Blue, 1997, Game 1 : 6rk/1p3p1p/2n2q2/1NQp1p2/8/PP5P/5PP1/2R3K1 b - - 2 27 last equal position
// 4 knights game : r1bqkb1r/pppp1ppp/2n2n2/4p3/4P3/2N2N2/PPPP1PPP/R1BQKB1R w KQkq - 0 1
// Final : R7/P5k1/8/8/5P2/8/r7/6K1 w - - 0 1


/*
.\cutechess-cli.exe `
  -engine cmd=.\jp_engine.exe name=MyEngine proto=uci `
  -engine cmd=.\stockfish.exe name=SF1320 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1320 `
  -engine cmd=.\stockfish.exe name=SF1340 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1340 `
  -engine cmd=.\stockfish.exe name=SF1360 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1360 `
  -engine cmd=.\stockfish.exe name=SF1380 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1380 `
  -engine cmd=.\stockfish.exe name=SF1400 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1400 `
  -engine cmd=.\stockfish.exe name=SF1420 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1420 `
  -engine cmd=.\stockfish.exe name=SF1440 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1440 `
  -engine cmd=.\stockfish.exe name=SF1460 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1460 `
  -tournament gauntlet `
  -games 50 `
  -rounds 2 `
  -each tc=10+0.05 `
  -pgnout results.pgn `
  -concurrency 8
*/

/*
.\cutechess-cli.exe `
  -engine cmd=.\jp_engine.exe name=MyEngine proto=uci `
  -engine cmd=.\stockfish.exe name=SF1500 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1500 `
  -tournament gauntlet `
  -games 50 `
  -rounds 6 `
  -each tc=10+0.05 `
  -pgnout results.pgn `
  -concurrency 8
*/
