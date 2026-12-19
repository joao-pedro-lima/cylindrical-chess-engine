#ifndef CORE_UTIL_H
#define CORE_UTIL_H

#include "core/types.h"    // Move, bool, uint64_t

/* Piece helpers (pieces are chars: uppercase = white, lowercase = black) */
char to_lower(char c);
char to_upper(char c);
bool is_upper(char c);
int  piece_color(char piece);    // 0 = white, 1 = black, -1 = empty
int  piece_index(char piece);    // 0-11 (Zobrist table index), -1 if empty

/* Move notation */
char* move_to_string(Move move, char* buffer);   // buffer must hold at least 6 chars
Move  string_to_move(const char* notation);      // "e2e4" or "e7e8q" -> Move

/* Platform helpers */
uint64_t  rand64(void);
long long current_time_ms(void);   // wall clock, milliseconds

#endif // CORE_UTIL_H
