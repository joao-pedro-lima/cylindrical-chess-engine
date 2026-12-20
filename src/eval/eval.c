#include "eval/eval.h"          // own public API: evaluate_position, piece_value
#include "eval/tables.h"        // EvalTables, CYLINDRICAL_TABLES, CLASSICAL_TABLES
#include "core/variant.h"       // g_variant
#include "core/util.h"          // to_lower, piece_color
#include "movegen/movegen.h"    // is_king_in_check

/* -----------------------------------------------------------------------
 * Tables of the current variant
 * ----------------------------------------------------------------------- */

static const EvalTables* active_tables(void) {
    return (g_variant == VARIANT_CLASSICAL) ? &CLASSICAL_TABLES : &CYLINDRICAL_TABLES;
}

int piece_value(char piece) {
    const int* value = active_tables()->piece_value;
    switch (piece) {
        case 'P': return  value[0];  case 'N': return  value[1];  case 'B': return  value[2];
        case 'R': return  value[3];  case 'Q': return  value[4];  case 'K': return  value[5];
        case 'p': return -value[0];  case 'n': return -value[1];  case 'b': return -value[2];
        case 'r': return -value[3];  case 'q': return -value[4];  case 'k': return -value[5];
        default:  return 0;
    }
}

/* -----------------------------------------------------------------------
 * Static evaluation
 * ----------------------------------------------------------------------- */

static int phase_value(char piece) {
    if (piece == 'P' || piece == 'p') return 0;
    if (piece == 'N' || piece == 'n') return 1;
    if (piece == 'B' || piece == 'b') return 1;
    if (piece == 'R' || piece == 'r') return 2;
    if (piece == 'Q' || piece == 'q') return 4;
    return 0;
}

int game_phase(GameState* state) {
    // 0 = opening/middlegame, 256 = endgame
    int material = 0;
    for (int i = 0; i < 64; i++) {
        char p = state->board[i];
        if (p != EMPTY)
            material += phase_value(p);
    }

    if (material > 24) material = 24;
    return (256 * (24 - material)) / 24;
}

static int pst_score(char piece, int sq_index,int phase) {
    // Black uses the mirrored table (square ^= 56)
    int sq = (piece_color(piece) == 1) ? (sq_index ^ 56) : sq_index;
    int sign = (piece_color(piece) == 0) ? 1 : -1;
    const EvalTables* t = active_tables();
    if (piece == 'P' || piece == 'p') return sign * (t->pawn[sq]);
    if (piece == 'N' || piece == 'n') return sign * (t->knight[sq]);
    if (piece == 'B' || piece == 'b') return sign * (t->bishop[sq]);
    if (piece == 'R' || piece == 'r') return sign * (t->rook[sq]);
    if (piece == 'Q' || piece == 'q') return sign * (t->queen[sq]);
    if (piece == 'K' || piece == 'k') return sign * ((t->king_midgame[sq] * (256 - phase) + t->king_endgame[sq] * (phase))/256);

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

/* Turns a target square (row, col) into a board index, following the variant's geometry:
 * rows never wrap (rank 1 and rank 8 are real edges); columns wrap on the cylinder
 * (the a-file and the h-file touch). Returns -1 when the square is off the board. */
static int target_square(int row, int col) {
    if (row < 0 || row > 7) return -1;
    if (g_variant == VARIANT_CYLINDRICAL) col = ((col % 8) + 8) % 8;
    else if (col < 0 || col > 7) return -1;
    return SQUARE(row, col);
}

/* Number of squares a sliding piece (bishop, rook, queen) can reach along `dirs`.
 * On the cylinder two directions can reach the same square (left and right along a rank,
 * or two diagonals that meet 4 ranks away): `counted` makes each square count once. */
static int sliding_mobility(const GameState* state, int row, int col, int color,
                            const int dirs[][2], int dir_count) {
    bool counted[64] = {false};
    int mobility = 0;
    for (int d = 0; d < dir_count; d++) {
        for (int step = 1; step < 8; step++) {  // 7 steps at most: the 8th would come back to the piece
            int sq = target_square(row + dirs[d][0] * step, col + dirs[d][1] * step);
            if (sq < 0) break;
            if (!counted[sq] && piece_color(state->board[sq]) != color) {
                mobility++;
                counted[sq] = true;
            }
            if (state->board[sq] != EMPTY) break;  // blocked
        }
    }
    return mobility;
}

static int piece_mobility(const GameState* state, int sq_index) {
    static const int KNIGHT_JUMPS[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
    static const int DIAGONALS[4][2]    = {{1,1},{1,-1},{-1,1},{-1,-1}};
    static const int LINES[4][2]        = {{0,1},{0,-1},{1,0},{-1,0}};
    static const int ALL_DIRS[8][2]     = {{0,1},{0,-1},{1,0},{-1,0},{1,1},{1,-1},{-1,1},{-1,-1}};

    char piece = state->board[sq_index];
    if (piece == EMPTY) return 0;

    char type = to_lower(piece);
    int color = piece_color(piece);
    int row = ROW_OF(sq_index), col = COL_OF(sq_index);

    if (type == 'n') {
        int mobility = 0;
        for (int i = 0; i < 8; i++) {
            int sq = target_square(row + KNIGHT_JUMPS[i][0], col + KNIGHT_JUMPS[i][1]);
            if (sq >= 0 && piece_color(state->board[sq]) != color) mobility++;
        }
        return mobility * MOBILITY_WEIGHT[1];
    }
    if (type == 'b') return sliding_mobility(state, row, col, color, DIAGONALS, 4) * MOBILITY_WEIGHT[2];
    if (type == 'r') return sliding_mobility(state, row, col, color, LINES, 4)     * MOBILITY_WEIGHT[3];
    if (type == 'q') return sliding_mobility(state, row, col, color, ALL_DIRS, 8)  * MOBILITY_WEIGHT[4];
    return 0;
}

static int evaluate_mobility(const GameState* state) {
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
