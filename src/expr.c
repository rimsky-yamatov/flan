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

/* a lambda copies what it uses from the surrounding code into its object */
static Var *capture(Ctx *c, const char *name) {
  for (int i = 0; i < c->capfields.n; i++) {
    Var *v = c->capfields.d[i];
    if (!strcmp(v->name, name)) return v;
  }
  Var *outer = local(c->parent, name);
  if (!outer && c->parent->is_lambda) outer = capture(c->parent, name);
  if (!outer) return NULL;
  Var *v = xalloc(sizeof *v);
  *v = *outer;
  v->where = V_ENV;
  v->idx = c->nenv++;
  v->owned = 0;
  push(&c->captures, outer);
  push(&c->capfields, v);
  return v;
}

/* top-level variables are globals, visible to every function */
static Vec globals;

