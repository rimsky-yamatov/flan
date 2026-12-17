/* expr.c - variables and expressions */
#include "gen.h"

static int nglobals;

static Var *local(Ctx *c, const char *name) {
  for (int i = c->vars.n - 1; i >= 0; i--) {
    Var *v = c->vars.d[i];
    if (!strcmp(v->name, name)) return v;
  }
  return NULL;
}

