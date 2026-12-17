/* types.c - static types, resolution and conversions */
#include "gen.h"

static Type ti = {Y_INT, 0, "int", {0}, 0}, tf = {Y_FLOAT, 0, "float", {0}, 0},
            tb = {Y_BOOL, 0, "bool", {0}, 0}, ts = {Y_STR, 0, "stringliteral", {0}, 0},
            tv = {Y_VOID, 0, "void", {0}, 0}, tn = {Y_NULL, 0, "null", {0}, 0};
Type *t_int = &ti, *t_float = &tf, *t_bool = &tb, *t_str = &ts, *t_void = &tv, *t_null = &tn;

Bind *bind(const char *name, Type *t) {
  Bind *b = xalloc(sizeof *b);
  b->name = fmt("%s", name);
  b->type = t;
  return b;
}

/* turn a written type into a concrete one, substituting template parameters */
Type *resolve(Type *t, Vec *tenv, int line) {
