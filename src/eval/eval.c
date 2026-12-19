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

static int piece_mobility(const GameState* state, int sq_index) {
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
