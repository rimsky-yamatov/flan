/* func.c - functions, lambdas, fibers and the module as a whole */
#include "gen.h"

Program *prog;
Vec func_queue;
static int nlambdas;

/* parameters are stored into variables so they can be assigned */
static void param_var(Ctx *c, const char *name, Type *t, int reg) {
  Var *v = declare_var(c, name, t);
  ins(c, "store.i64 %s, %%p%d", var_address(c, v).r, reg);
}

