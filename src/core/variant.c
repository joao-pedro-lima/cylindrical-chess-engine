#include "core/variant.h"
#include "core/util.h"      // to_lower

Variant g_variant = VARIANT_CYLINDRICAL;

const char* variant_name(Variant variant) {
    return variant == VARIANT_CLASSICAL ? "classical" : "cylindrical";
}

// Case-insensitive comparison of a whole word
static bool same_word(const char* a, const char* b) {
    while (*a && *b && to_lower(*a) == to_lower(*b)) { a++; b++; }
    return *a == '\0' && *b == '\0';
}

bool parse_variant(const char* name, Variant* variant) {
    if (same_word(name, "cylindrical")) { *variant = VARIANT_CYLINDRICAL; return true; }
    if (same_word(name, "classical"))   { *variant = VARIANT_CLASSICAL;   return true; }
    return false;
}
