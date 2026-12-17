/* stmt.c - statements */
#include "gen.h"

/* run @del for the value and owner objects declared since `mark` */
void destroy_from(Ctx *c, int mark, Var *keep) {
  for (int i = c->vars.n - 1; i >= mark; i--) {
    Var *v = c->vars.d[i];
    if (v == keep || !v->owned || v->type->kind != Y_CLASS) continue;
    Func *del = NULL;
    for (Class *k = v->type->cls; k && !del; k = k->base)
      for (int j = 0; j < k->methods.n; j++) {
        Func *f = k->methods.d[j];
        if (!strcmp(f->name, "@del")) del = f;
      }
    if (!del) continue;
    Val o = load_at(c, var_address(c, v), v->type);
    int live = c->nlabel++, out = c->nlabel++;
    branch(c, o, live, out);
    label(c, live);
    invoke(c, del, &o, 0, NULL, del->line);
    store_at(c, offset(c, o, 8), konst(c, t_int, 0));
    jump(c, out);
    label(c, out);
  }
}

static Val clone_object(Ctx *c, Val v) {
  Val two[2] = {v, konst(c, t_int, v.t->cls->nslots * 8)};
  return call_named(c, v.t, "f___clone", 2, two);
}

/* the value of a variable declared without an initialiser */
static Val default_value(Ctx *c, Type *t, int line) {
  if (t->kind == Y_STR) return str_lit(c, "", 0);
  if (t->kind == Y_LIST) return call_named(c, t, "f___listnew", 0, NULL);
  if (t->kind == Y_CLASS && t->mode == M_VALUE) {
    Vec none = {0};
    return construct(c, t->cls, &none, line);
  }
  return konst(c, t, 0);
}

