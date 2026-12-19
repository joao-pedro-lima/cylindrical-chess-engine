#include <stdio.h>
#include <stdlib.h>    // atoi
#include <string.h>
#include <stdbool.h>

#include "uci/uci.h"
#include "search/search.h"    // g_state, g_stop, uci_search, MAX_DEPTH
#include "search/tt.h"        // tt_clear
#include "board/board.h"
#include "movegen/movegen.h"
#include "core/util.h"
#include "core/zobrist.h"     // init_zobrist
#include "core/variant.h"     // g_variant, parse_variant, variant_name

/* -----------------------------------------------------------------------
 * UCI protocol
 * ----------------------------------------------------------------------- */

static void handle_uci(void) {
    printf("id name JP 1.0\n");
    printf("id author JP\n");
    printf("option name Hash type spin default 64 min 1 max 1024\n");
    printf("option name Variant type combo default %s var cylindrical var classical\n",
           variant_name(g_variant));
    printf("uciok\n");
    fflush(stdout);
}

static void handle_isready(void) {
    printf("readyok\n");
    fflush(stdout);
}

// "setoption name Variant value classical" (other options are ignored)
static void handle_setoption(const char* line) {
    const char* name  = strstr(line, "name ");
    const char* value = strstr(line, "value ");
    if (!name || !value || strncmp(name + 5, "Variant", 7) != 0) return;

    Variant variant;
    if (!parse_variant(value + 6, &variant)) {
        printf("info string unknown variant '%s'\n", value + 6);
        fflush(stdout);
        return;
    }
    if (variant != g_variant) {
        g_variant = variant;
        init_game(&g_state);   // material_score depends on the variant's piece values
        tt_clear();            // stored scores come from the other variant
    }
}

static void handle_ucinewgame(void) {
    init_game(&g_state);
    tt_clear();
}

static void handle_position(const char* line) {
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
            // Play the move without checking legality to stay in sync
            // even if the move comes from a cylindrical board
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

static void handle_go(const char* line) {
    int wtime = -1, btime = -1, winc = 0, binc = 0;
    int movetime = -1, depth = 6, movestogo = 30;
    bool infinite = false, depth_forced = false;

    const char* tok;
    if (strstr(line, "infinite"))          infinite  = true;
    if ((tok = strstr(line, "depth")))     { depth = atoi(tok + 6); depth_forced = true; }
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
    } else if (depth_forced) {
        limit_ms = 0;
    } else if (movetime > 0) {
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

static void handle_stop(void) {
    g_stop = true;
}

void uci_loop(void) {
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
        else if (strncmp(line, "setoption", 9) == 0) handle_setoption(line);
        else if (strcmp(line, "quit")          == 0) break;
        else if (strncmp(line, "ismate", 6) == 0) {
            // Replies "mate 1" or "mate 0"
            MoveList list;
            generate_pseudo_legal_moves(&g_state, &list);
            filter_legal_moves(&g_state, &list);
            bool in_check = is_king_in_check(&g_state, g_state.side_to_move);
            if (list.count == 0 && in_check)
                printf("mate 1\n");
            else if (list.count == 0)
                printf("mate 0\n");  // stalemate
            else
                printf("mate -1\n"); // game continues
            fflush(stdout);
        }
        else if (strncmp(line, "islegal ", 8) == 0) {   
            // Checks whether a move is legal under the current variant's rules
            // "islegal e2e4" → "legal 1" or "legal 0"
            Move c = string_to_move(line + 8);
            printf("legal %d\n", is_legal(&g_state, c) ? 1 : 0);
            fflush(stdout);
        }
    }
}
