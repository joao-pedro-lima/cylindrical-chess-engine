#ifndef DEBUG_INTERACTIVE_H
#define DEBUG_INTERACTIVE_H

/* Plays a game in the terminal: the engine (ai_color: 0 = white, 1 = black)
 * against a human typing moves like e2e4. */
void game_loop(char* fen, int depth, int ai_color);

/* Prints the best move for a position (chess puzzle). */
void solve_puzzle(char* fen, int depth);

#endif // DEBUG_INTERACTIVE_H
