#ifndef SEARCH_SEARCH_H
#define SEARCH_SEARCH_H

#include <stdbool.h>
#include "core/types.h"       // GameState, Move
#include "search/ordering.h"   // SearchInfo

#define INF_SCORE      1000000

/* Fills the late-move-reduction table. */
void init_lmr(void);

/* Fixed-depth search with iterative deepening (interactive mode / puzzles). */
Move find_best_move(GameState* state, int max_depth);

/* Time-limited search on g_state (UCI mode). */
Move uci_search(int max_depth, long long limit_ms);

/* Current position in UCI mode, and the flag that stops the search. */
extern GameState g_state;
extern bool      g_stop;

#endif // SEARCH_SEARCH_H
