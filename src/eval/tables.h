#ifndef EVAL_TABLES_H
#define EVAL_TABLES_H

/* -----------------------------------------------------------------------
 * Evaluation tables: everything in the evaluation that is tuned per variant.
 * One set per variant: tables_cylindrical.c, tables_classical.c.
 * ----------------------------------------------------------------------- */

typedef struct {
    /* Piece-square tables, from white's point of view (a8 = index 0);
     * black uses the mirrored square (sq ^ 56). */
    int pawn[64];
    int knight[64];
    int bishop[64];
    int rook[64];
    int queen[64];
    int king_midgame[64];
    int king_endgame[64];

    /* Material value of each white piece, in order P, N, B, R, Q, K
     * (black pieces have the same values with a minus sign). */
    int piece_value[6];
} EvalTables;

extern const EvalTables CYLINDRICAL_TABLES;
extern const EvalTables CLASSICAL_TABLES;

#endif // EVAL_TABLES_H
