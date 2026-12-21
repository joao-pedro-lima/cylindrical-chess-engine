#include <stdio.h>
#include <time.h>    // clock

#include "debug/perft.h"
#include "board/board.h"
#include "movegen/movegen.h"

// ======================================================================================================================================
// PERFT — Leaf node counting (move generation test)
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
//   - the number of leaf nodes at that depth (perft)
//   - the number of legal moves at the root (the same on every line)
//   - the CPU time taken (clock())
// Despite the name, it does not "divide" (no per-root-move breakdown).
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

    for (int depth = 1; depth <= max_depth; depth++) {
        clock_t start = clock();
        uint64_t nodes = perft(&state, depth);
        clock_t end = clock();

        long long millis = (long long)(end - start) * 1000 / CLOCKS_PER_SEC;
        // TODO(bug 3): %llu is used for a uint64_t, which is unsigned long on 64-bit Linux (-Wformat warning);
        // use PRIu64 from <inttypes.h>.
        printf("  %-8d %-20llu %-15d %lld ms\n", depth, nodes, root_move_count, millis);
    }
    printf("------------------------------------------------------------\n");
}
