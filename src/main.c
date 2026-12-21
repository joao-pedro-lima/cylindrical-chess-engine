#include <stdio.h>

#include "core/zobrist.h"       // init_zobrist
#include "core/variant.h"       // g_variant, parse_variant
#include "search/tt.h"          // tt_clear
#include "search/search.h"      // init_lmr
#include "uci/uci.h"            // uci_loop
#include "debug/interactive.h"  // game_loop (used by the commented-out main)
#include "debug/perft.h"        // perft_divide (used by the commented-out main)

/* -----------------------------------------------------------------------
 * main
 * ----------------------------------------------------------------------- */
// Two versions; the markers around them pick the one that is compiled:
//   /*  ...  //*/   is a block comment (disabled),
//   //* ...  //*/   is two line comments (enabled).
// To swap them, write "//*" for the first opener and "/*" for the second.
/*
int main(void) {
    // g_variant = VARIANT_CLASSICAL;   // uncomment to play / test the classical rules
    init_zobrist();
    tt_clear();
    init_lmr();

    // Example: perft from the "Kiwipete" position
    // perft_divide("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 1 1", 6);

    // Or a normal game:
    game_loop("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 9, 1);
    return 0;
}
//*/

//*
// Usage: chess_engine [cylindrical|classical]   (default: cylindrical)
// A GUI can also switch it: setoption name Variant value classical
int main(int argc, char** argv) {
    if (argc > 1 && !parse_variant(argv[1], &g_variant)) {
        fprintf(stderr, "unknown variant '%s' (expected cylindrical or classical)\n", argv[1]);
        return 1;
    }

    init_zobrist();
    tt_clear();
    init_lmr();
    uci_loop();
    return 0;
}
//*/

// Kasparov vs Deep Blue, 1997, Game 1 : 6rk/1p3p1p/2n2q2/1NQp1p2/8/PP5P/5PP1/2R3K1 b - - 2 27 last equal position
// 4 knights game : r1bqkb1r/pppp1ppp/2n2n2/4p3/4P3/2N2N2/PPPP1PPP/R1BQKB1R w KQkq - 0 1
// Final : R7/P5k1/8/8/5P2/8/r7/6K1 w - - 0 1


/*
.\cutechess-cli.exe `
  -engine cmd=.\jp_engine.exe name=MyEngine proto=uci `
  -engine cmd=.\stockfish.exe name=SF1320 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1320 `
  -engine cmd=.\stockfish.exe name=SF1340 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1340 `
  -engine cmd=.\stockfish.exe name=SF1360 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1360 `
  -engine cmd=.\stockfish.exe name=SF1380 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1380 `
  -engine cmd=.\stockfish.exe name=SF1400 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1400 `
  -engine cmd=.\stockfish.exe name=SF1420 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1420 `
  -engine cmd=.\stockfish.exe name=SF1440 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1440 `
  -engine cmd=.\stockfish.exe name=SF1460 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1460 `
  -tournament gauntlet `
  -games 50 `
  -rounds 2 `
  -each tc=10+0.05 `
  -pgnout results.pgn `
  -concurrency 8
*/

/*
.\cutechess-cli.exe `
  -engine cmd=.\jp_engine.exe name=MyEngine proto=uci `
  -engine cmd=.\stockfish.exe name=SF1500 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1500 `
  -tournament gauntlet `
  -games 50 `
  -rounds 6 `
  -each tc=10+0.05 `
  -pgnout results.pgn `
  -concurrency 8
*/
