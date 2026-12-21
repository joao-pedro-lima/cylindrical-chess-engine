#ifndef CORE_VARIANT_H
#define CORE_VARIANT_H

#include <stdbool.h>

/* -----------------------------------------------------------------------
 * Rules variant
 *
 * The engine plays both variants; the only code that depends on it is
 * move generation (movegen/) and the evaluation (eval/: the tables and
 * the mobility geometry).
 *   VARIANT_CYLINDRICAL: the a-file and the h-file are adjacent (wrap-around)
 *   VARIANT_CLASSICAL:   normal chess board
 * ----------------------------------------------------------------------- */

typedef enum { VARIANT_CYLINDRICAL, VARIANT_CLASSICAL } Variant;

/* Current variant (cylindrical by default). Change it before setting up a
 * position: material_score is computed with the variant's piece values. */
extern Variant g_variant;

/* "cylindrical" or "classical" */
const char* variant_name(Variant variant);

/* Parses "cylindrical" / "classical" (case-insensitive); returns false if unknown. */
bool parse_variant(const char* name, Variant* variant);

#endif // CORE_VARIANT_H
