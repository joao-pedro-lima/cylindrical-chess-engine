#include <stdio.h>     // printf
#include <stdlib.h>    // abs
#include <string.h>    // memset
#include <time.h>      // clock
#include <math.h>      // log

#include "search/search.h"
#include "search/tt.h"
#include "board/board.h"
#include "movegen/movegen.h"
#include "eval/eval.h"
#include "core/util.h"
#include "core/zobrist.h"

/* -----------------------------------------------------------------------
 * Late move reductions
 * ----------------------------------------------------------------------- */

static int lmr_table[MAX_DEPTH][MAX_MOVES];

void init_lmr(void) {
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
 * Negamax + alpha-beta + Quiescence
 * ----------------------------------------------------------------------- */

static int quiescence(GameState* state, int alpha, int beta,int depth) {
    int score = evaluate_position(state);

    if (depth <= 0) return score;

    if (score >= beta) return beta;
    if (score > alpha)  alpha = score;

    MoveList list;
    generate_pseudo_legal_moves(state, &list);

    for (int i = 0; i < list.count; i++) {
        Move c = list.moves[i];
        if (!is_capture_move(state, c) && !c.promotion) continue;  // filter before playing

        if (!is_legal(state, c)) continue;  // filter after the move (exposes the king)
        Undo undo = make_move(state, c);
        
        int capture_score = -quiescence(state, -beta, -alpha,depth-1);
        unmake_move(state, c, undo);

        if (capture_score >= beta) return beta;
        if (capture_score > alpha) alpha = capture_score;
    }

    return alpha;
}

static int negamax(GameState* state, int depth, int alpha, int beta, SearchInfo* info) {
    uint64_t key     = state->hash;
    int original_alpha = alpha;

    int cached_score;
    Move tt_move = {-1, -1, '\0'};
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
    
    bool is_endgame = (game_phase(state) > 192);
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
        bool is_capture = is_capture_move(state, c);
        bool is_promotion = (c.promotion != '\0');

        int color = piece_color(state->board[c.from]);
        Undo undo = make_move(state, c);
        if (is_king_in_check(state, color)) {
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

        Move tt_move = {-1, -1, '\0'};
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
 * Time-limited search (UCI mode)
 * ----------------------------------------------------------------------- */

GameState g_state;
bool      g_stop      = false;
static long long g_start_ms  = 0;
static long long g_limit_ms = 0;
static long long g_nodes     = 0;

static int quiescence_uci(GameState* state, int alpha, int beta,int depth) {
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
        if (!is_capture_move(state, c) && !c.promotion) continue;

        int color = piece_color(state->board[c.from]);
        int gain = is_en_passant(state, c) ? 100 : abs(piece_value(state->board[c.to]));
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

static int negamax_uci(GameState* state, int depth, int alpha, int beta, SearchInfo* info) {
    g_nodes++;
    if ((g_nodes & 1023) == 0) {
        if (g_limit_ms > 0 && current_time_ms() - g_start_ms >= g_limit_ms)
            g_stop = true;
    }
    if (g_stop) return 0;

    uint64_t key      = state->hash;
    int original_alpha = alpha;

    int cached_score;
    Move tt_move = {-1, -1, '\0'};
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

    bool is_endgame = (game_phase(state) > 192);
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
        bool is_capture = is_capture_move(state, c);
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
            for (int i = 0; i < list.count; i++) {
                if (list.moves[i].from == best.from
                    && list.moves[i].to == best.to
                    && list.moves[i].promotion == best.promotion) {
                    Move tmp = list.moves[0];
                    list.moves[0] = list.moves[i];
                    list.moves[i] = tmp;
                    break;
                }
            }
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
