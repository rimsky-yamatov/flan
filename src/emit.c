/* emit.c - writing Raicho textual IR. Every Flan value is an i64. */
#include "gen.h"

Str module_funcs, module_data;
static int nstrings;

