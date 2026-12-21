#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L   // clock_gettime (POSIX wall clock)
#endif

#include <stdlib.h>      // rand
#include <time.h>        // clock_gettime, struct timespec
#ifdef _WIN32
#include <windows.h>     // QueryPerformanceCounter (wall clock)
#endif

#include "core/util.h"

/* -----------------------------------------------------------------------
 * Piece helpers
 * ----------------------------------------------------------------------- */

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

int piece_index(char piece) {
    switch(piece) {
        case 'P': return 0; case 'N': return 1; case 'B': return 2;
        case 'R': return 3; case 'Q': return 4; case 'K': return 5;
        case 'p': return 6; case 'n': return 7; case 'b': return 8;
        case 'r': return 9; case 'q': return 10; case 'k': return 11;
        default:  return -1;
    }
}

/* -----------------------------------------------------------------------
 * Move notation
 * ----------------------------------------------------------------------- */

char* move_to_string(Move move, char* buffer) {
    buffer[0] = 'a' + COL_OF(move.from);
    buffer[1] = '8' - ROW_OF(move.from);
    buffer[2] = 'a' + COL_OF(move.to);
    buffer[3] = '8' - ROW_OF(move.to);
    if (move.promotion) {
        // TODO(bug 7): the promotion is copied as stored, and movegen stores white promotions in uppercase, so
        // a white promotion is sent as "e7e8Q" (bestmove, info pv); UCI expects lowercase and strict parsers reject it.
        buffer[4] = move.promotion;
        buffer[5] = '\0';
    } else {
        buffer[4] = '\0';
    }
    return buffer;
}

// No validation: squares can be out of range (is_legal checks them)
// TODO(bug 16): the length is not checked either: an input shorter than 4 chars is read past its '\0'
// (indeterminate bytes of game_loop's input[], or whatever follows the token in a UCI line).
Move string_to_move(const char* notation) {
    Move move;
    move.from = SQUARE('8' - notation[1], notation[0] - 'a');
    move.to   = SQUARE('8' - notation[3], notation[2] - 'a');
    move.promotion = (notation[4] != '\0') ? notation[4] : '\0';
    return move;
}

/* -----------------------------------------------------------------------
 * Platform helpers
 * ----------------------------------------------------------------------- */

/* 64 random bits from five 15-bit chunks that do not overlap (0, 15, 30, 45, 60).
 * The mask keeps exactly 15 bits per call: rand() gives only 15 bits on Windows
 * (RAND_MAX = 32767) but 31 on Linux, and overlapping chunks joined with | would
 * set some bits to 1 three times out of four. */
uint64_t rand64(void) {
    uint64_t r = 0;
    for (int shift = 0; shift < 64; shift += 15)
        // TODO(bug 4): rand()'s sequence differs between Windows and Linux, so the Zobrist keys, and the hash
        // of every position, differ per OS; a self-contained generator (e.g. splitmix64) would fix it.
        r |= (uint64_t)(rand() & 0x7FFF) << shift;
    return r;
}

long long current_time_ms(void) {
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
