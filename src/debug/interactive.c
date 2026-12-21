#include <stdio.h>

#include "debug/interactive.h"
#include "search/search.h"    // find_best_move
#include "board/board.h"
#include "movegen/movegen.h"
#include "core/util.h"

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

            MoveList list;
            generate_pseudo_legal_moves(&state, &list);
        
            for (int i = 0; i < list.count; i++) {
                GameState copy = state;                     // work on a copy
                int color = piece_color(copy.board[list.moves[i].from]);
                make_move(&copy, list.moves[i]);
                if (is_king_in_check(&copy, color)) continue; // illegal, skip
                char notation[6];
                printf("  %s\n", move_to_string(list.moves[i], notation));
                // copy is discarded — original state is untouched
            }

            char input[6];
            if (scanf("%5s", input) != 1) break;

            Move player_move = string_to_move(input);
            // TODO(bug 1): is_legal does not check that the piece can move like that, so moves that are
            // not in the list above (e.g. e2e5, or a pawn reaching the last rank without promoting) are played.
            if (!is_legal(&state, player_move)) {
                printf("Invalid move!\n");
                continue;
            }

            make_move(&state, player_move);
            printf("\n");
            print_board(&state);
        }

        // TODO(bug 19): only checkmate ends the game here. A stalemated human player is not detected (the AI's
        // stalemate is, above): the loop keeps asking for a move instead of declaring a draw.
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
